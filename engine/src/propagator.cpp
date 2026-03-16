#include "propagator.hpp"
#include <cmath>
#include <algorithm>

namespace odin {

Vec3 accel_j2(const Vec3& r) {
    double r2    = r.norm2();
    double r1    = std::sqrt(r2);
    double r5    = r2 * r2 * r1;
    double z2_r2 = (r.z * r.z) / r2;
    double c     = 1.5 * J2 * MU * R_E * R_E / r5;
    return {
        c * r.x * (5.0 * z2_r2 - 1.0),
        c * r.y * (5.0 * z2_r2 - 1.0),
        c * r.z * (5.0 * z2_r2 - 3.0)
    };
}

Vec3 total_accel(const Vec3& r) {
    double r1 = r.norm();
    double r3 = r1 * r1 * r1;
    Vec3 grav = r * (-MU / r3);
    return grav + accel_j2(r);
}

State6 rk4_step(const State6& s, double dt) {
    auto deriv = [](const State6& q) -> State6 {
        Vec3 a = total_accel(q.r);
        return { q.v, a, 0.0 };
    };
    State6 k1 = deriv(s);
    State6 k2 = deriv(s + k1 * (dt * 0.5));
    State6 k3 = deriv(s + k2 * (dt * 0.5));
    State6 k4 = deriv(s + k3 * dt);
    State6 result;
    result.r = s.r + (k1.r + k2.r * 2.0 + k3.r * 2.0 + k4.r) * (dt / 6.0);
    result.v = s.v + (k1.v + k2.v * 2.0 + k3.v * 2.0 + k4.v) * (dt / 6.0);
    result.t = s.t + dt;
    return result;
}

State6 propagate(State6 s, double total_dt) {
    double remaining = total_dt;
    while (remaining > INTEGRATION_EPS) {
        double step = std::min(RK4_DT, remaining);
        s = rk4_step(s, step);
        remaining -= step;
    }
    return s;
}

std::vector<State6> propagate_trace(State6 s, double total_dt, double interval_s) {
    std::vector<State6> trace;
    trace.push_back(s);
    double elapsed = 0.0;
    while (elapsed < total_dt) {
        double step = std::min(interval_s, total_dt - elapsed);
        // Sub-integrate with RK4_DT steps
        double sub = step;
        State6 cur = s;
        while (sub > INTEGRATION_EPS) {
            double dt = std::min(RK4_DT, sub);
            cur = rk4_step(cur, dt);
            sub -= dt;
        }
        s = cur;
        elapsed += step;
        trace.push_back(s);
    }
    return trace;
}

void eci_to_geo(const Vec3& r, double epoch_unix, double& lat_deg, double& lon_deg, double& alt_km) {
    // GMST (radians)
    double jd   = epoch_unix / SECONDS_PER_DAY + UNIX_EPOCH_JD;
    double T    = (jd - J2000_EPOCH_JD) / JULIAN_CENTURY_DAYS;
    double gmst_deg = GMST_J2000_DEG + EARTH_ROT_RATE_DEG_DAY * (jd - J2000_EPOCH_JD)
                    + GMST_QUAD_COEFF * T * T - T * T * T / GMST_CUBIC_DENOM;
    double gmst = std::fmod(gmst_deg * DEG_TO_RAD, 2.0 * M_PI);
    if (gmst < 0) gmst += 2.0 * M_PI;

    // ECI → ECEF rotation
    double cos_g = std::cos(gmst), sin_g = std::sin(gmst);
    double xe =  r.x * cos_g + r.y * sin_g;
    double ye = -r.x * sin_g + r.y * cos_g;
    double ze =  r.z;

    double p = std::sqrt(xe * xe + ye * ye);
    lat_deg  = std::atan2(ze, p) * RAD_TO_DEG;  // geocentric, approximate
    lon_deg  = std::atan2(ye, xe) * RAD_TO_DEG;
    alt_km   = r.norm() - R_E;
}

RTNMatrix rtn_frame(const State6& s) {
    Vec3 R = s.r.normalized();
    Vec3 N = s.r.cross(s.v).normalized();
    Vec3 T = N.cross(R);
    return {R, T, N};
}

double fuel_consumed(double dv_kms, double current_mass_kg) {
    return current_mass_kg * (1.0 - std::exp(-dv_kms / (ISP * G0_KMS)));
}

double apply_burn(SatelliteState& sat, const Vec3& dv_eci) {
    double dv_mag = dv_eci.norm();
    double m_wet  = DRY_MASS + sat.fuel_kg;
    double dm     = fuel_consumed(dv_mag, m_wet);
    sat.fuel_kg  -= dm;
    if (sat.fuel_kg < 0) sat.fuel_kg = 0;
    sat.state.v  += dv_eci;
    sat.last_burn_t = sat.state.t;
    return dm;
}

Vec3 recovery_dv(const SatelliteState& sat, double max_time_s) {
    Vec3 dr = sat.state.r - sat.nominal_slot.r;
    double drift = dr.norm();
    if (drift < SLOT_RADIUS) return {0, 0, 0};

    // Simple: prograde/retrograde burn to adjust semi-major axis for phasing
    double a = sat.state.r.norm();  // approximate SMA
    double n = std::sqrt(MU / (a * a * a));  // mean motion, rad/s
    // Phase difference in radians (approximate, along-track dominant)
    Vec3 T = sat.state.v.normalized();
    double along_track = dr.dot(T);
    // Required delta-v to close along_track in max_time_s:
    // From CW: delta_x ≈ (2/n) * dv_T  → dv_T = n * delta_x / 2
    double dv_T = n * along_track / 2.0;
    // Clamp to MAX_DV
    if (std::abs(dv_T) > MAX_DV) dv_T = (dv_T > 0 ? MAX_DV : -MAX_DV);
    return T * dv_T;
}

} // namespace odin
