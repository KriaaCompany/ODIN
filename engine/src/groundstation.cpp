#include "groundstation.hpp"
#include "propagator.hpp"
#include <cmath>

namespace odin {

static const std::vector<GroundStation> STATIONS = {
    {"GS-001", "ISTRAC_Bengaluru",  13.0333 * DEG_TO_RAD,   77.5167 * DEG_TO_RAD, 0.820,  5.0 * DEG_TO_RAD},
    {"GS-002", "Svalbard",          78.2297 * DEG_TO_RAD,   15.4077 * DEG_TO_RAD, 0.400,  5.0 * DEG_TO_RAD},
    {"GS-003", "Goldstone",         35.4266 * DEG_TO_RAD, -116.8900 * DEG_TO_RAD, 1.000, 10.0 * DEG_TO_RAD},
    {"GS-004", "Punta_Arenas",     -53.1500 * DEG_TO_RAD,  -70.9167 * DEG_TO_RAD, 0.030,  5.0 * DEG_TO_RAD},
    {"GS-005", "IIT_Delhi",         28.5450 * DEG_TO_RAD,   77.1926 * DEG_TO_RAD, 0.225, 15.0 * DEG_TO_RAD},
    {"GS-006", "McMurdo",          -77.8463 * DEG_TO_RAD,  166.6682 * DEG_TO_RAD, 0.010,  5.0 * DEG_TO_RAD},
};

const std::vector<GroundStation>& get_ground_stations() { return STATIONS; }

// GMST in radians
static double gmst_rad(double epoch_unix) {
    double jd   = epoch_unix / SECONDS_PER_DAY + UNIX_EPOCH_JD;
    double T    = (jd - J2000_EPOCH_JD) / JULIAN_CENTURY_DAYS;
    double gmst = GMST_J2000_DEG + EARTH_ROT_RATE_DEG_DAY * (jd - J2000_EPOCH_JD)
                + GMST_QUAD_COEFF * T * T - T * T * T / GMST_CUBIC_DENOM;
    gmst = std::fmod(gmst, DEG_PER_REV);
    if (gmst < 0) gmst += DEG_PER_REV;
    return gmst * DEG_TO_RAD;
}

// Station ECEF position → ECI
static Vec3 station_eci(const GroundStation& gs, double epoch_unix) {
    double gmst = gmst_rad(epoch_unix);
    // Station ECEF (approximate sphere)
    double r_s = R_E + gs.elev_km;
    double xe  = r_s * std::cos(gs.lat_rad) * std::cos(gs.lon_rad);
    double ye  = r_s * std::cos(gs.lat_rad) * std::sin(gs.lon_rad);
    double ze  = r_s * std::sin(gs.lat_rad);
    // Rotate ECEF → ECI by GMST
    return {
        xe * std::cos(gmst) - ye * std::sin(gmst),
        xe * std::sin(gmst) + ye * std::cos(gmst),
        ze
    };
}

bool has_los(const Vec3& sat_r, const GroundStation& gs, double epoch_unix) {
    Vec3 gs_pos  = station_eci(gs, epoch_unix);
    Vec3 to_sat  = sat_r - gs_pos;

    // Elevation angle from station to satellite
    // Station local up vector (unit normal from Earth center through station)
    Vec3 up      = gs_pos.normalized();
    double sin_el = up.dot(to_sat.normalized());
    double el     = std::asin(std::max(-1.0, std::min(1.0, sin_el)));
    return el >= gs.min_elev_rad;
}

bool any_station_los(const Vec3& sat_r, double epoch_unix) {
    for (const auto& gs : STATIONS)
        if (has_los(sat_r, gs, epoch_unix)) return true;
    return false;
}

double find_next_los_window(const State6& sat_state, double window_s, double time_step_s) {
    State6 cur = sat_state;
    for (double t = 0; t <= window_s; t += time_step_s) {
        if (any_station_los(cur.r, cur.t)) return t;
        cur = propagate(cur, time_step_s);
    }
    return -1.0;
}

} // namespace odin
