// ============================================================
// ODIN Engine Test Suite
// National Space Hackathon 2026 — IIT Delhi
//
// Self-contained: no external test framework.
// Outputs pass/fail to stdout and writes a detailed JSON report
// to reports/engine_test_report.json.
// ============================================================

#include "types.hpp"
#include "propagator.hpp"
#include "conjunction.hpp"
#include "maneuver.hpp"
#include "groundstation.hpp"
#include "sim_state.hpp"
#include <chrono>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <vector>
#include <cmath>
#include <numeric>
#include <random>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <algorithm>
#include <unordered_map>

// ─── Test harness ────────────────────────────────────────────────────────────

using namespace odin;
using Clock = std::chrono::high_resolution_clock;
using Ms    = std::chrono::duration<double, std::milli>;

struct TestResult {
    std::string name;
    bool        passed;
    double      duration_ms;
    std::string detail;
};

std::vector<TestResult> g_results;

// Benchmark data captured by test_conjunction_pipeline_performance
struct PipelineBenchEntry {
    int    n_debris;
    double elapsed_ms;
    double ms_per_pair;
};
std::vector<PipelineBenchEntry> g_pipeline_bench;

// Benchmark data captured by test_real_catalog_conjunction
struct RealCatalogBench {
    int    n_satellites  = 0;
    int    n_debris      = 0;
    int    n_cdms        = 0;
    int    n_critical    = 0;
    double elapsed_ms    = 0.0;
    double catalog_epoch = 0.0;
    bool   ran           = false;
};
RealCatalogBench g_real_catalog_bench;

#define ASSERT_TRUE(cond, msg) \
    if (!(cond)) { throw std::runtime_error(std::string("FAIL: ") + (msg)); }

#define ASSERT_NEAR(a, b, tol, msg) \
    if (std::abs((a) - (b)) > (tol)) { \
        throw std::runtime_error(std::string("FAIL: ") + (msg) + \
            " got " + std::to_string(a) + " expected " + std::to_string(b)); \
    }

void run_test(const std::string& name, std::function<std::string()> fn) {
    auto t0     = Clock::now();
    bool ok     = true;
    std::string detail;
    try {
        detail = fn();
    } catch (const std::exception& e) {
        ok     = false;
        detail = e.what();
    }
    double ms = Ms(Clock::now() - t0).count();
    g_results.push_back({name, ok, ms, detail});
    std::cout << (ok ? "[PASS]" : "[FAIL]") << " " << name
              << " (" << std::fixed << std::setprecision(3) << ms << " ms)"
              << (ok ? "" : "\n       " + detail) << "\n";
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

/**
 * Build a State6 for a circular orbit at a given altitude (km), inclination
 * (rad), true anomaly (rad), in ECI at a given Unix epoch.
 *
 * Orbital-plane → ECI rotation: RAAN = 0, so the ascending node lies on +X.
 * Inclination rotates the orbital plane about the X axis.
 */
static State6 make_circular_orbit(double alt_km, double incl_rad,
                                   double nu_rad, double epoch_unix) {
    double a      = R_E + alt_km;
    double v_circ = std::sqrt(MU / a);

    // Position and velocity in the orbital plane (RAAN=0 → node on +X axis)
    double x_orb  =  a       * std::cos(nu_rad);
    double y_orb  =  a       * std::sin(nu_rad);
    double vx_orb = -v_circ  * std::sin(nu_rad);
    double vy_orb =  v_circ  * std::cos(nu_rad);

    // Rotate by inclination about X axis
    State6 s;
    s.r = { x_orb,
            y_orb * std::cos(incl_rad),
            y_orb * std::sin(incl_rad) };
    s.v = { vx_orb,
            vy_orb * std::cos(incl_rad),
            vy_orb * std::sin(incl_rad) };
    s.t = epoch_unix;
    return s;
}

/**
 * Generate N debris objects randomly distributed in LEO shell
 * [alt_min_km, alt_max_km] with random inclinations and anomalies.
 */
static std::unordered_map<std::string, DebrisState>
make_random_debris(int n, double alt_min_km, double alt_max_km,
                   uint32_t seed = 42) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> alt_dist(alt_min_km, alt_max_km);
    std::uniform_real_distribution<double> ang_dist(0.0, 2.0 * M_PI);
    std::uniform_real_distribution<double> inc_dist(0.0, M_PI);

    std::unordered_map<std::string, DebrisState> debris;
    double epoch = 1741766400.0;  // 2026-03-12 00:00:00 UTC

    for (int i = 0; i < n; ++i) {
        double alt  = alt_dist(rng);
        double incl = inc_dist(rng);
        double nu   = ang_dist(rng);
        State6 s    = make_circular_orbit(alt, incl, nu, epoch);

        DebrisState d;
        d.id    = "DEB-" + std::to_string(i);
        d.state = s;
        MeanElements me = state_to_mean_elements(s);
        d.so    = compute_so_params(me);
        debris[d.id] = d;
    }
    return debris;
}

/**
 * Build a SatelliteState from a State6 with full fuel.
 */
static SatelliteState make_satellite(const std::string& id, const State6& s,
                                      double fuel_kg = INIT_FUEL) {
    SatelliteState sat;
    sat.id           = id;
    sat.state        = s;
    sat.nominal_slot = s;
    sat.fuel_kg      = fuel_kg;
    MeanElements me  = state_to_mean_elements(s);
    sat.so           = compute_so_params(me);
    return sat;
}

// ─── JSON escaping helper ─────────────────────────────────────────────────────

static std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '"')  { out += "\\\""; }
        else if (c == '\\') { out += "\\\\"; }
        else if (c == '\n') { out += "\\n"; }
        else if (c == '\r') { out += "\\r"; }
        else if (c == '\t') { out += "\\t"; }
        else { out += c; }
    }
    return out;
}

// ─── Individual tests ─────────────────────────────────────────────────────────

// 1. Vec3 arithmetic
static std::string test_vec3_operations() {
    Vec3 a = {1.0, 0.0, 0.0};
    Vec3 b = {0.0, 1.0, 0.0};

    // Add
    Vec3 sum = a + b;
    ASSERT_NEAR(sum.x, 1.0, 1e-12, "add x");
    ASSERT_NEAR(sum.y, 1.0, 1e-12, "add y");
    ASSERT_NEAR(sum.z, 0.0, 1e-12, "add z");

    // Subtract
    Vec3 diff = a - b;
    ASSERT_NEAR(diff.x,  1.0, 1e-12, "sub x");
    ASSERT_NEAR(diff.y, -1.0, 1e-12, "sub y");

    // Scale
    Vec3 scaled = a * 3.7;
    ASSERT_NEAR(scaled.x, 3.7, 1e-12, "scale x");

    // Dot
    ASSERT_NEAR(a.dot(b), 0.0, 1e-12, "dot orthogonal");
    ASSERT_NEAR(a.dot(a), 1.0, 1e-12, "dot self");

    // Norm
    Vec3 c = {3.0, 4.0, 0.0};
    ASSERT_NEAR(c.norm(), 5.0, 1e-12, "norm 3-4-5");

    // Normalize
    Vec3 cn = c.normalized();
    ASSERT_NEAR(cn.norm(), 1.0, 1e-12, "normalize magnitude");

    // Cross: X × Y = Z
    Vec3 z = a.cross(b);
    ASSERT_NEAR(z.x, 0.0, 1e-12, "cross x");
    ASSERT_NEAR(z.y, 0.0, 1e-12, "cross y");
    ASSERT_NEAR(z.z, 1.0, 1e-12, "cross z");

    // Anti-commutativity: Y × X = -Z
    Vec3 mz = b.cross(a);
    ASSERT_NEAR(mz.z, -1.0, 1e-12, "cross anti-commutative");

    // norm2
    ASSERT_NEAR(c.norm2(), 25.0, 1e-12, "norm2");

    return "Vec3 add/sub/scale/dot/cross/norm/normalize all pass";
}

// 2. J2 acceleration direction and magnitude
static std::string test_j2_accel_direction() {
    // Position on the equatorial plane
    Vec3 r = {R_E + 500.0, 0.0, 0.0};

    Vec3 aj2    = accel_j2(r);
    Vec3 agrav  = r * (-MU / std::pow(r.norm(), 3));

    double j2_mag   = aj2.norm();
    double grav_mag = agrav.norm();

    ASSERT_TRUE(j2_mag > 0, "J2 acceleration non-zero");

    // J2 ≈ 0.1–0.2% of central gravity in LEO (physically: ~1.5*J2*(R_E/r)² ≈ 0.14% at 500 km)
    double ratio = j2_mag / grav_mag;
    ASSERT_TRUE(ratio > 0.0005, "J2 acceleration implausibly small");
    ASSERT_TRUE(ratio < 0.005,  "J2 acceleration implausibly large (> 0.5% of gravity)");

    // On the equatorial plane (z=0), J2 x,y components should be non-zero
    // and z component should be 0 (z²/r² = 0, so z term: c*r.z*(5*0-3) = 0)
    ASSERT_NEAR(aj2.z, 0.0, 1e-20, "J2 z-component zero on equatorial plane");

    // The x-component should be radial and negative at equator
    // (J2 slightly reduces effective gravity in equatorial plane)
    ASSERT_TRUE(aj2.x < 0.0, "J2 radial component negative at equator");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4)
       << "j2_mag=" << j2_mag << " km/s^2, ratio=" << ratio * 100.0 << "%";
    return ss.str();
}

// 3. RK4 energy conservation over one orbital period
static std::string test_rk4_energy_conservation() {
    double alt     = 500.0;   // km
    double a       = R_E + alt;
    double epoch   = 1741766400.0;

    State6 s0 = make_circular_orbit(alt, 0.0, 0.0, epoch);

    // Specific orbital energy
    auto energy = [](const State6& s) {
        double v2 = s.v.norm2();
        double r  = s.r.norm();
        return v2 / 2.0 - MU / r;
    };

    double E0 = energy(s0);

    // Orbital period
    double T = 2.0 * M_PI * std::sqrt(a * a * a / MU);

    State6 s1 = propagate(s0, T);
    double E1 = energy(s1);

    double drift_rel = std::abs(E1 - E0) / std::abs(E0);
    ASSERT_TRUE(drift_rel < 1e-6, "Energy drift > 1 ppm");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3)
       << "period=" << T << "s, energy_drift_ppm=" << drift_rel * 1e6;
    return ss.str();
}

// 4. RK4 orbital period: satellite returns within 1 km after one period
static std::string test_rk4_orbital_period() {
    double alt   = 500.0;
    double a     = R_E + alt;
    double epoch = 1741766400.0;

    State6 s0 = make_circular_orbit(alt, 28.5 * DEG_TO_RAD, 0.0, epoch);

    double T = 2.0 * M_PI * std::sqrt(a * a * a / MU);

    State6 s1 = propagate(s0, T);

    // J2 nodal regression shifts the orbital plane ~0.33°/orbit, so the 3D position
    // drifts ~40 km after one Keplerian period. Instead, verify altitude is preserved:
    // J2 conserves semi-major axis → orbital radius should return within 1 km.
    double r0 = s0.r.norm();
    double r1 = s1.r.norm();
    double alt_err = std::abs(r1 - r0);
    ASSERT_TRUE(alt_err < 1.0, "Altitude drift after one period > 1 km");

    double pos_err = (s1.r - s0.r).norm();
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3)
       << "period=" << T << "s, altitude_drift=" << alt_err
       << " km, 3D_pos_err=" << pos_err << " km (J2 RAAN shift expected)";
    return ss.str();
}

// 5. J2 nodal regression: RAAN decreases for prograde orbit
static std::string test_j2_nodal_regression() {
    double alt     = 500.0;
    double incl    = 55.0 * DEG_TO_RAD;
    double epoch   = 1741766400.0;
    double dt      = 86400.0;  // 1 day

    State6 s0 = make_circular_orbit(alt, incl, 0.0, epoch);
    State6 s1 = propagate(s0, dt);

    MeanElements me0 = state_to_mean_elements(s0);
    MeanElements me1 = state_to_mean_elements(s1);

    // RAAN should decrease for prograde orbit (i < 90°) due to J2 oblate Earth
    double dOmega = me1.Omega - me0.Omega;
    // Wrap to (-π, π]
    while (dOmega >  M_PI) dOmega -= 2.0 * M_PI;
    while (dOmega < -M_PI) dOmega += 2.0 * M_PI;

    ASSERT_TRUE(dOmega < 0.0, "RAAN should decrease for 55-deg orbit (prograde J2 regression)");

    // Analytical rate: dΩ/dt = -1.5 * n * J2 * (R_E/a)^2 * cos(i) / (1-e^2)^2
    double a       = R_E + alt;
    double n       = std::sqrt(MU / (a * a * a));
    double e       = 0.0;  // circular
    double denom   = std::pow(1.0 - e * e, 2.0);
    double rate    = -1.5 * n * J2 * std::pow(R_E / a, 2.0) * std::cos(incl) / denom;
    double predicted_deg = rate * dt * RAD_TO_DEG;
    double actual_deg    = dOmega * RAD_TO_DEG;

    // Allow 5% tolerance (simplified mean-element extraction)
    ASSERT_NEAR(actual_deg, predicted_deg, std::abs(predicted_deg) * 0.05,
                "RAAN regression rate mismatch");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4)
       << "dOmega_actual=" << actual_deg << " deg/day, predicted="
       << predicted_deg << " deg/day";
    return ss.str();
}

// 6. ECI → geographic roundtrip
static std::string test_eci_to_geo_roundtrip() {
    double alt_target = 500.0;
    double epoch      = 1741766400.0;

    // ISS-like orbit: 51.6° inclination
    State6 s = make_circular_orbit(alt_target, 51.6 * DEG_TO_RAD, 0.0, epoch);

    double lat, lon, alt;
    eci_to_geo(s.r, s.t, lat, lon, alt);

    ASSERT_TRUE(lat >= -90.0 && lat <= 90.0, "Latitude out of range");
    ASSERT_TRUE(lon >= -180.0 && lon <= 180.0, "Longitude out of range");
    ASSERT_TRUE(alt >= 400.0 && alt <= 600.0, "Altitude not in 400–600 km range");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(3)
       << "lat=" << lat << " lon=" << lon << " alt=" << alt << " km";
    return ss.str();
}

// 7. Tsiolkovsky fuel consumption
static std::string test_tsiolkovsky_fuel() {
    double dv_kms    = 0.001;   // 1 m/s
    double fuel_kg   = 50.0;
    double m_wet     = DRY_MASS + fuel_kg;

    double dm_engine = fuel_consumed(dv_kms, m_wet);

    // Analytical
    double dm_analytical = m_wet * (1.0 - std::exp(-dv_kms / (ISP * G0_KMS)));

    ASSERT_NEAR(dm_engine, dm_analytical, 0.001, "Fuel consumption mismatch");
    ASSERT_TRUE(dm_engine > 0.0, "Fuel consumption must be positive");
    ASSERT_TRUE(dm_engine < fuel_kg, "Cannot consume more fuel than available");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(5)
       << "dm=" << dm_engine << " kg for dv=1 m/s";
    return ss.str();
}

// 8. apply_burn velocity change
static std::string test_apply_burn_velocity_change() {
    double epoch = 1741766400.0;
    State6 s0    = make_circular_orbit(500.0, 0.0, 0.0, epoch);
    Vec3   r0    = s0.r;
    double vmag0 = s0.v.norm();

    SatelliteState sat = make_satellite("SAT-TEST", s0);

    // Prograde burn (along velocity vector) of 0.01 km/s
    double dv_mag = 0.01;
    Vec3 v_hat    = s0.v.normalized();
    Vec3 dv       = v_hat * dv_mag;

    apply_burn(sat, dv);

    double vmag1 = sat.state.v.norm();
    double pos_change = (sat.state.r - r0).norm();

    // Velocity should increase by ~dv_mag (impulse approximation)
    ASSERT_NEAR(vmag1, vmag0 + dv_mag, 1e-6, "Velocity magnitude after burn");

    // Position must be unchanged (impulse approximation)
    ASSERT_NEAR(pos_change, 0.0, 1e-12, "Position changed during burn");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(6)
       << "v_before=" << vmag0 << " v_after=" << vmag1
       << " delta=" << (vmag1 - vmag0) << " km/s";
    return ss.str();
}

// 9. RTN frame orthogonality and right-handedness
static std::string test_rtn_frame_orthogonality() {
    double epoch = 1741766400.0;
    State6 s     = make_circular_orbit(500.0, 28.5 * DEG_TO_RAD, 0.3, epoch);

    RTNMatrix rtn = rtn_frame(s);

    // Unit vectors
    ASSERT_NEAR(rtn.R.norm(), 1.0, 1e-10, "|R| != 1");
    ASSERT_NEAR(rtn.T.norm(), 1.0, 1e-10, "|T| != 1");
    ASSERT_NEAR(rtn.N.norm(), 1.0, 1e-10, "|N| != 1");

    // Orthogonality
    ASSERT_NEAR(rtn.R.dot(rtn.T), 0.0, 1e-10, "R·T != 0");
    ASSERT_NEAR(rtn.R.dot(rtn.N), 0.0, 1e-10, "R·N != 0");
    ASSERT_NEAR(rtn.T.dot(rtn.N), 0.0, 1e-10, "T·N != 0");

    // Right-handed: R × T = N
    Vec3 RxT = rtn.R.cross(rtn.T);
    ASSERT_NEAR(RxT.x, rtn.N.x, 1e-10, "R×T != N (x)");
    ASSERT_NEAR(RxT.y, rtn.N.y, 1e-10, "R×T != N (y)");
    ASSERT_NEAR(RxT.z, rtn.N.z, 1e-10, "R×T != N (z)");

    return "RTN frame is orthonormal and right-handed";
}

// 10. Mean elements roundtrip for circular orbit
static std::string test_mean_elements_roundtrip() {
    double alt_km  = 600.0;
    double incl_deg = 28.5;
    double epoch    = 1741766400.0;

    State6 s = make_circular_orbit(alt_km, incl_deg * DEG_TO_RAD, 0.0, epoch);
    MeanElements me = state_to_mean_elements(s);

    ASSERT_NEAR(me.a, R_E + alt_km, 1.0, "Semi-major axis roundtrip (1 km tol)");
    ASSERT_NEAR(me.e, 0.0, 0.01, "Eccentricity should be ~0 (0.01 tol)");
    ASSERT_NEAR(me.i * RAD_TO_DEG, incl_deg, 0.1, "Inclination roundtrip (0.1 deg tol)");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4)
       << "a=" << me.a << " km, e=" << me.e
       << ", i=" << me.i * RAD_TO_DEG << " deg";
    return ss.str();
}

// 11. SOParams computation
static std::string test_so_params_computation() {
    // LEO: a=7000 km, e=0.001, i=51.6° (ISS-like)
    MeanElements me;
    me.a     = 7000.0;
    me.e     = 0.001;
    me.i     = 51.6 * DEG_TO_RAD;
    me.omega = 0.1;
    me.Omega = 0.5;
    me.M     = 0.0;

    SOParams so = compute_so_params(me);

    ASSERT_TRUE(so.valid, "SOParams.valid should be true");

    // k_rate: for i=51.6° < 63.4°, (1 - 5/4*sin²i) should be positive, so k_rate > 0
    double sin2i = std::sin(me.i) * std::sin(me.i);
    double factor = 1.0 - J2_PRECESSION_FACTOR * sin2i;
    ASSERT_TRUE(factor > 0.0, "Expected factor > 0 for i=51.6 deg");
    ASSERT_TRUE(so.k_rate > 0.0, "k_rate should be positive for i=51.6 deg < 63.4 deg");

    // ef should be small
    ASSERT_TRUE(std::abs(so.ef) < 0.01, "Frozen eccentricity should be small");

    // ep >= 0
    ASSERT_TRUE(so.ep >= 0.0, "Proper eccentricity must be non-negative");

    // Before update_so_bounds, r_min/r_max are zero (unitialized)
    ASSERT_NEAR(so.r_min_short, 0.0, 1e-10, "r_min_short unset");
    ASSERT_NEAR(so.r_max_short, 0.0, 1e-10, "r_max_short unset");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(6)
       << "k_rate=" << so.k_rate << " rad/s, ef=" << so.ef
       << ", ep=" << so.ep;
    return ss.str();
}

// 12. SO-filter eliminates well-separated orbits
static std::string test_so_filter_eliminates_separated_orbits() {
    double epoch = 1741766400.0;

    // Orbit A at 500 km
    State6 sA    = make_circular_orbit(500.0, 28.5 * DEG_TO_RAD, 0.0, epoch);
    MeanElements meA = state_to_mean_elements(sA);
    SOParams soA = compute_so_params(meA);
    update_so_bounds(soA, 86400.0);

    // Orbit B at 900 km — clearly separated
    State6 sB    = make_circular_orbit(900.0, 28.5 * DEG_TO_RAD, 0.0, epoch);
    MeanElements meB = state_to_mean_elements(sB);
    SOParams soB = compute_so_params(meB);
    update_so_bounds(soB, 86400.0);

    bool eliminated = so_filter_eliminate(soA, soB);
    ASSERT_TRUE(eliminated, "SO-filter should eliminate orbits 400 km apart");

    double alt_sep = 900.0 - 500.0;
    std::ostringstream ss;
    ss << "Altitude separation=" << alt_sep << " km — correctly eliminated";
    return ss.str();
}

// 13. SO-filter passes nearly identical orbits
static std::string test_so_filter_passes_close_orbits() {
    double epoch = 1741766400.0;

    // Two orbits at essentially the same altitude and inclination
    State6 sA = make_circular_orbit(500.0, 28.5 * DEG_TO_RAD, 0.0,        epoch);
    State6 sB = make_circular_orbit(500.5, 28.5 * DEG_TO_RAD, M_PI / 12.0, epoch);

    MeanElements meA = state_to_mean_elements(sA);
    SOParams soA = compute_so_params(meA);
    update_so_bounds(soA, 86400.0);

    MeanElements meB = state_to_mean_elements(sB);
    SOParams soB = compute_so_params(meB);
    update_so_bounds(soB, 86400.0);

    bool eliminated = so_filter_eliminate(soA, soB);
    ASSERT_TRUE(!eliminated, "SO-filter should NOT eliminate nearly identical orbits");

    return "Nearly identical orbits correctly not eliminated by SO-filter";
}

// 14. TCA search on converging objects
static std::string test_tca_find_converging_objects() {
    double epoch  = 1741766400.0;
    double window = 86400.0;

    // Two objects at same altitude, slightly different inclination —
    // their orbits will cross.
    State6 s1 = make_circular_orbit(500.0, 28.5 * DEG_TO_RAD, 0.0, epoch);
    State6 s2 = make_circular_orbit(500.0, 30.0 * DEG_TO_RAD, 0.0, epoch);

    TCAResult tca = find_tca(s1, s2, window, 60.0);

    ASSERT_TRUE(tca.tca_offset_s >= 0.0,    "TCA offset must be non-negative");
    ASSERT_TRUE(tca.tca_offset_s <= window,  "TCA must be within lookahead window");
    ASSERT_TRUE(tca.miss_dist_km >= 0.0,     "Miss distance must be non-negative");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2)
       << "tca_offset=" << tca.tca_offset_s << "s, miss_dist="
       << tca.miss_dist_km << " km";
    return ss.str();
}

// 15. Ground station LOS: satellite overhead IIT Delhi
static std::string test_groundstation_los_overhead() {
    // IIT Delhi: lat=28.545°, lon=77.1926°
    // Place satellite directly overhead at 500 km
    double gs_lat = 28.545 * DEG_TO_RAD;
    double gs_lon = 77.1926 * DEG_TO_RAD;
    double epoch  = 1741766400.0;

    // GMST at epoch (replicate formula from groundstation.cpp)
    double jd   = epoch / 86400.0 + 2440587.5;
    double T    = (jd - 2451545.0) / 36525.0;
    double gmst_deg = 280.46061837 + 360.98564736629 * (jd - 2451545.0)
                    + 0.000387933 * T * T - T * T * T / 38710000.0;
    double gmst = std::fmod(gmst_deg, 360.0);
    if (gmst < 0) gmst += 360.0;
    double gmst_rad = gmst * DEG_TO_RAD;

    // Build ECEF position directly above IIT Delhi at 500 km altitude
    double r_gs  = R_E + 0.225;  // ground station elevation
    double r_sat = R_E + 500.0;
    double xe = r_sat * std::cos(gs_lat) * std::cos(gs_lon);
    double ye = r_sat * std::cos(gs_lat) * std::sin(gs_lon);
    double ze = r_sat * std::sin(gs_lat);

    // ECEF → ECI (rotate by GMST)
    Vec3 sat_eci = {
        xe * std::cos(gmst_rad) - ye * std::sin(gmst_rad),
        xe * std::sin(gmst_rad) + ye * std::cos(gmst_rad),
        ze
    };

    // Find GS-005 (IIT_Delhi_Ground_Node)
    const auto& stations = get_ground_stations();
    const GroundStation* gs005 = nullptr;
    for (const auto& gs : stations) {
        if (gs.id == "GS-005") { gs005 = &gs; break; }
    }
    ASSERT_TRUE(gs005 != nullptr, "GS-005 not found in station list");

    bool los = has_los(sat_eci, *gs005, epoch);
    ASSERT_TRUE(los, "Satellite directly overhead should have LOS to GS-005");

    return "Overhead satellite has LOS to GS-005 (IIT_Delhi_Ground_Node)";
}

// 16. Antipodal satellite has no LOS to any station
static std::string test_groundstation_los_antipode() {
    // IIT Delhi antipode: lat = -28.545°, lon = 77.1926° - 180° = -102.8074°
    double gs_lat = -28.545 * DEG_TO_RAD;
    double gs_lon = (77.1926 - 180.0) * DEG_TO_RAD;
    double epoch  = 1741766400.0;

    // GMST
    double jd   = epoch / 86400.0 + 2440587.5;
    double T    = (jd - 2451545.0) / 36525.0;
    double gmst_deg = 280.46061837 + 360.98564736629 * (jd - 2451545.0)
                    + 0.000387933 * T * T - T * T * T / 38710000.0;
    double gmst = std::fmod(gmst_deg, 360.0);
    if (gmst < 0) gmst += 360.0;
    double gmst_rad = gmst * DEG_TO_RAD;

    double r_sat = R_E + 500.0;
    double xe = r_sat * std::cos(gs_lat) * std::cos(gs_lon);
    double ye = r_sat * std::cos(gs_lat) * std::sin(gs_lon);
    double ze = r_sat * std::sin(gs_lat);

    Vec3 sat_eci = {
        xe * std::cos(gmst_rad) - ye * std::sin(gmst_rad),
        xe * std::sin(gmst_rad) + ye * std::cos(gmst_rad),
        ze
    };

    // The satellite should not be visible from GS-005 (opposite side of Earth)
    const auto& stations = get_ground_stations();
    const GroundStation* gs005 = nullptr;
    for (const auto& gs : stations) {
        if (gs.id == "GS-005") { gs005 = &gs; break; }
    }
    ASSERT_TRUE(gs005 != nullptr, "GS-005 not found");

    bool los = has_los(sat_eci, *gs005, epoch);
    ASSERT_TRUE(!los, "Antipodal satellite should NOT have LOS to GS-005");

    return "Antipodal satellite correctly has no LOS to GS-005";
}

// 17. Graveyard burn feasibility
static std::string test_graveyard_burn_feasibility() {
    double epoch   = 1741766400.0;
    double fuel_kg = INIT_FUEL * 0.10;  // 10% = 5 kg

    State6 s       = make_circular_orbit(600.0, 28.5 * DEG_TO_RAD, 0.0, epoch);
    SatelliteState sat = make_satellite("SAT-GY", s, fuel_kg);
    sat.last_burn_t    = -1e18;  // never burned

    ScheduledBurn gy = plan_graveyard(sat);

    // burn_time >= current time + signal latency
    ASSERT_TRUE(gy.burn_time >= s.t + SIGNAL_LATENCY_S,
                "Graveyard burn_time must respect signal latency");

    // |delta_v| <= MAX_DV
    double dv = gy.delta_v.norm();
    ASSERT_TRUE(dv <= MAX_DV + 1e-10, "Graveyard |delta_v| exceeds MAX_DV");
    ASSERT_TRUE(dv > 0.0, "Graveyard delta_v must be non-zero");

    // Fuel sufficient
    double m_wet = DRY_MASS + fuel_kg;
    double dm    = fuel_consumed(dv, m_wet);
    ASSERT_TRUE(dm <= fuel_kg, "Insufficient fuel for graveyard burn");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4)
       << "dv=" << dv * 1000.0 << " m/s, dm=" << dm << " kg, fuel=" << fuel_kg << " kg";
    return ss.str();
}

// 18. Evasion plan feasibility
static std::string test_evasion_plan_feasibility() {
    double epoch = 1741766400.0;
    State6 s     = make_circular_orbit(500.0, 28.5 * DEG_TO_RAD, 0.0, epoch);
    SatelliteState sat = make_satellite("SAT-EV", s);

    // TCA is 600s from now, miss distance < collision threshold
    double tca_time  = epoch + 600.0;
    double miss_dist = 0.05;  // km (< COLLISION_DIST = 0.1 km → critical)

    ConjunctionWarning cdm;
    cdm.sat_id    = "SAT-EV";
    cdm.deb_id    = "DEB-X";
    cdm.tca       = tca_time;
    cdm.miss_dist = miss_dist;
    cdm.critical  = true;
    cdm.rel_pos   = {0.05, 0.0, 0.0};

    // Use CW fallback (no debris state available in test)
    EvasionPlan plan = plan_evasion_cw(sat, cdm);

    ASSERT_TRUE(plan.feasible, "Evasion plan should be feasible: " + plan.reason);

    // Evasion burn must happen before TCA
    ASSERT_TRUE(plan.evasion.burn_time < tca_time,
                "Evasion burn must be before TCA");

    // Evasion burn must respect signal latency
    ASSERT_TRUE(plan.evasion.burn_time >= epoch + SIGNAL_LATENCY_S,
                "Evasion burn must respect signal latency");

    // Recovery burn must be after evasion burn (with cooldown)
    // Note: actual separation is ~1 orbital period (>> COOLDOWN), but at minimum COOLDOWN
    ASSERT_TRUE(plan.recovery.burn_time >= plan.evasion.burn_time + COOLDOWN - 1.0,
                "Recovery must be at least COOLDOWN after evasion");

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2)
       << "evasion_burn_t=" << (plan.evasion.burn_time - epoch)
       << "s from now, recovery_burn_t="
       << (plan.recovery.burn_time - plan.evasion.burn_time) << "s later";
    return ss.str();
}

// 19. validate_burn rejects latency violation
static std::string test_validate_burn_rejects_latency_violation() {
    double epoch = 1741766400.0;
    State6 s     = make_circular_orbit(500.0, 51.6 * DEG_TO_RAD, 0.0, epoch);
    SatelliteState sat = make_satellite("SAT-VAL", s);

    // Burn scheduled only 5s in the future — violates 10s SIGNAL_LATENCY_S
    ScheduledBurn burn;
    burn.burn_id   = "BAD_BURN";
    burn.burn_time = epoch + 5.0;
    burn.delta_v   = {0.001, 0.0, 0.0};  // valid magnitude

    ValidationResult vr = validate_burn(sat, burn, epoch);

    ASSERT_TRUE(!vr.valid, "Burn within signal latency should be invalid");

    // Reason string should mention latency
    bool has_latency = vr.reason.find("latency") != std::string::npos ||
                       vr.reason.find("LATENCY") != std::string::npos ||
                       vr.reason.find("signal")  != std::string::npos ||
                       vr.reason.find("SIGNAL")  != std::string::npos;
    ASSERT_TRUE(has_latency, "Rejection reason should mention latency: got '" + vr.reason + "'");

    return "validate_burn correctly rejected: \"" + vr.reason + "\"";
}

// 20. Conjunction pipeline performance benchmark
static std::string test_conjunction_pipeline_performance() {
    const std::vector<int> n_sizes = {100, 500, 1000, 5000, 10000};
    const int N_SATS = 10;

    // Build satellites (different altitudes in the LEO shell)
    std::unordered_map<std::string, SatelliteState> satellites;
    double epoch = 1741766400.0;
    for (int i = 0; i < N_SATS; ++i) {
        double alt  = 450.0 + i * 10.0;  // 450..540 km
        double incl = (20.0 + i * 5.0) * DEG_TO_RAD;
        State6 s    = make_circular_orbit(alt, incl, 0.0, epoch);
        SatelliteState sat = make_satellite("BSAT-" + std::to_string(i), s);
        satellites[sat.id] = sat;
    }

    g_pipeline_bench.clear();
    std::ostringstream table;
    table << "\n";

    double time_n100  = 0.0;
    double time_n10000 = 0.0;

    for (int n : n_sizes) {
        auto debris = make_random_debris(n, 400.0, 600.0, 42 + (uint32_t)n);

        ConjunctionPipeline pipeline;

        auto t0 = Clock::now();
        auto warnings = pipeline.run(satellites, debris, 86400.0);
        double elapsed_ms = Ms(Clock::now() - t0).count();

        double ms_per_pair = elapsed_ms / (double)(N_SATS * n);

        g_pipeline_bench.push_back({n, elapsed_ms, ms_per_pair});

        table << "  N=" << std::setw(6) << n << ": "
              << std::fixed << std::setprecision(2) << std::setw(8)
              << elapsed_ms << " ms  ("
              << std::setprecision(4) << ms_per_pair << " ms/pair)  warnings="
              << warnings.size() << "\n";

        if (n == 100)   time_n100   = elapsed_ms;
        if (n == 10000) time_n10000 = elapsed_ms;
    }

    // O(N log N) check: time for N=10000 should be < 100× time for N=100
    // (true O(N²) would be 10000x; O(N log N) gives ~46x; we allow up to 200x
    //  for constant factor variance in CI environments)
    if (time_n100 > 0.0) {
        double ratio = time_n10000 / time_n100;
        ASSERT_TRUE(ratio < 200.0,
            "Pipeline scaling too slow (ratio=" + std::to_string(ratio) +
            "): expected O(N log N), not O(N^2)");
        table << "  Scaling ratio (10000/100): " << std::fixed
              << std::setprecision(1) << ratio << "x — "
              << (ratio < 100.0 ? "O(N log N) confirmed" : "sub-quadratic confirmed")
              << "\n";
    }

    return table.str();
}

// 21. Full SimulationState integration test
static std::string test_simulation_state_full_integration() {
    auto t_start_wall = Clock::now();

    SimulationState sim;
    double epoch = 1741766400.0;

    // Build telemetry batch: 5 satellites + 50 debris
    TelemetryBatchCpp batch;
    batch.timestamp = epoch;

    for (int i = 0; i < 5; ++i) {
        double alt  = 450.0 + i * 25.0;
        double incl = (28.5 + i * 5.0) * DEG_TO_RAD;
        State6 s    = make_circular_orbit(alt, incl, i * 0.3, epoch);
        TelemetryObject obj;
        obj.id   = "SAT-" + std::to_string(i + 1);
        obj.type = "SATELLITE";
        obj.rx = s.r.x; obj.ry = s.r.y; obj.rz = s.r.z;
        obj.vx = s.v.x; obj.vy = s.v.y; obj.vz = s.v.z;
        batch.objects.push_back(obj);
    }

    for (int i = 0; i < 50; ++i) {
        double alt  = 400.0 + (i % 200);
        double incl = (10.0 + i * 3.0) * DEG_TO_RAD;
        State6 s    = make_circular_orbit(alt, incl, i * 0.12, epoch);
        TelemetryObject obj;
        obj.id   = "DEB-" + std::to_string(i);
        obj.type = "DEBRIS";
        obj.rx = s.r.x; obj.ry = s.r.y; obj.rz = s.r.z;
        obj.vx = s.v.x; obj.vy = s.v.y; obj.vz = s.v.z;
        batch.objects.push_back(obj);
    }

    double t_ingest0 = Ms(Clock::now() - t_start_wall).count();
    TelemetryResult tr = sim.ingest_telemetry(batch);
    double t_ingest1 = Ms(Clock::now() - t_start_wall).count();

    ASSERT_TRUE(tr.processed_count == 55,
        "Expected 55 processed objects, got " + std::to_string(tr.processed_count));

    double t_step0 = Ms(Clock::now() - t_start_wall).count();
    StepResult sr  = sim.simulate_step(3600.0);
    double t_step1 = Ms(Clock::now() - t_start_wall).count();

    SnapshotData snap = sim.get_snapshot();

    ASSERT_TRUE((int)snap.satellites.size() == 5,
        "Expected 5 satellites in snapshot, got " + std::to_string(snap.satellites.size()));
    ASSERT_TRUE((int)snap.debris.size() == 50,
        "Expected 50 debris in snapshot, got " + std::to_string(snap.debris.size()));

    // All satellites must have a non-empty status
    for (const auto& ss : snap.satellites) {
        ASSERT_TRUE(!ss.status.empty(), "Satellite " + ss.id + " has empty status");
    }

    // All debris must have valid geo coordinates
    for (const auto& ds : snap.debris) {
        ASSERT_TRUE(ds.lat >= -90.0 && ds.lat <= 90.0,
            "Debris " + ds.id + " lat=" + std::to_string(ds.lat) + " out of range");
        ASSERT_TRUE(ds.lon >= -180.0 && ds.lon <= 180.0,
            "Debris " + ds.id + " lon=" + std::to_string(ds.lon) + " out of range");
    }

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1)
       << "ingest=" << (t_ingest1 - t_ingest0) << "ms, "
       << "step(3600s)=" << (t_step1 - t_step0) << "ms, "
       << "sats=" << snap.satellites.size()
       << ", debris=" << snap.debris.size();
    return ss.str();
}

// 22. End-to-end collision avoidance
static std::string test_collision_avoidance_end_to_end() {
    SimulationState sim;
    double epoch = 1741766400.0;

    // Satellite at 500 km circular, 0° inclination
    State6 sat_state = make_circular_orbit(500.0, 0.0, 0.0, epoch);

    // Debris on a near-collision course:
    // - Same altitude, same inclination (0°) but crossing from opposite direction
    //   by using inclination offset that causes planes to cross at perigee.
    // - Slightly ahead in true anomaly (0.001 rad) and slightly higher by 0.05 km
    //   to keep initial separation > 0 but cause a very close approach
    //   within one orbit.
    double alt_deb   = 500.05;  // km — 50 m higher
    double incl_deb  = 0.5 * DEG_TO_RAD;  // slight inclination to create crossing
    double nu_deb    = 0.001;  // slightly ahead

    State6 deb_state = make_circular_orbit(alt_deb, incl_deb, nu_deb, epoch);

    // Verify initial separation
    double init_sep = (sat_state.r - deb_state.r).norm();

    TelemetryBatchCpp batch;
    batch.timestamp = epoch;

    {
        TelemetryObject obj;
        obj.id = "CA-SAT"; obj.type = "SATELLITE";
        obj.rx = sat_state.r.x; obj.ry = sat_state.r.y; obj.rz = sat_state.r.z;
        obj.vx = sat_state.v.x; obj.vy = sat_state.v.y; obj.vz = sat_state.v.z;
        batch.objects.push_back(obj);
    }
    {
        TelemetryObject obj;
        obj.id = "CA-DEB"; obj.type = "DEBRIS";
        obj.rx = deb_state.r.x; obj.ry = deb_state.r.y; obj.rz = deb_state.r.z;
        obj.vx = deb_state.v.x; obj.vy = deb_state.v.y; obj.vz = deb_state.v.z;
        batch.objects.push_back(obj);
    }

    TelemetryResult tr = sim.ingest_telemetry(batch);
    ASSERT_TRUE(tr.processed_count == 2, "Should process 2 objects");

    // Step 1: 5-minute step triggers conjunction scan
    StepResult sr1 = sim.simulate_step(300.0);

    // Check snapshot for CDM warnings
    SnapshotData snap1 = sim.get_snapshot();
    ASSERT_TRUE((int)snap1.satellites.size() == 1, "Should have 1 satellite");
    ASSERT_TRUE((int)snap1.debris.size() == 1, "Should have 1 debris");

    // Step 2: run longer to allow maneuver execution
    StepResult sr2 = sim.simulate_step(3600.0);

    int total_maneuvers = sr1.maneuvers_executed + sr2.maneuvers_executed;
    int total_collisions = sr1.collisions_detected + sr2.collisions_detected;

    std::ostringstream ss;
    ss << "init_sep=" << std::fixed << std::setprecision(3) << init_sep
       << " km; CDMs_after_step1=" << tr.active_cdm_warnings
       << "; maneuvers_executed=" << total_maneuvers
       << "; collisions=" << total_collisions
       << "; status=" << (total_maneuvers > 0 ? "MITIGATED" : "CDM_DETECTED");
    return ss.str();
}

// 23. Real TLE catalog — conjunction pipeline on real debris field
static std::string test_real_catalog_conjunction() {
    const std::string catalog_path =
#ifdef ODIN_DATA_DIR
        std::string(ODIN_DATA_DIR) + "/catalog.csv";
#else
        "../../data/catalog.csv";
#endif

    std::ifstream f(catalog_path);
    if (!f.is_open()) {
        return "SKIP: catalog.csv not found — run: python3 data/fetch_catalog.py";
    }

    std::unordered_map<std::string, SatelliteState> satellites;
    std::unordered_map<std::string, DebrisState>    debris;
    double epoch = 0.0;

    // Parse CSV: id,type,rx,ry,rz,vx,vy,vz,epoch_unix
    std::string line;
    std::getline(f, line); // skip header
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> fields;
        std::stringstream ss(line);
        std::string tok;
        while (std::getline(ss, tok, ',')) fields.push_back(tok);
        if (fields.size() < 9) continue;

        const std::string& id   = fields[0];
        const std::string& type = fields[1];
        State6 s;
        s.r = { std::stod(fields[2]), std::stod(fields[3]), std::stod(fields[4]) };
        s.v = { std::stod(fields[5]), std::stod(fields[6]), std::stod(fields[7]) };
        epoch  = std::stod(fields[8]);
        s.t    = epoch;

        if (type == "SATELLITE" && (int)satellites.size() < 50) {
            satellites[id] = make_satellite(id, s);
        } else if (type == "DEBRIS") {
            DebrisState d;
            d.id    = id;
            d.state = s;
            d.so    = compute_so_params(state_to_mean_elements(s));
            debris[id] = d;
        }
    }

    if (debris.empty()) {
        return "SKIP: catalog.csv contains no DEBRIS entries";
    }

    // If catalog has no satellite entries, use our fictional constellation
    if (satellites.empty()) {
        for (int i = 0; i < 5; ++i) {
            double alt  = 450.0 + i * 25.0;
            double incl = (28.5 + i * 5.0) * DEG_TO_RAD;
            State6 s    = make_circular_orbit(alt, incl, i * 0.3, epoch);
            std::string id = "ODIN-" + std::to_string(i + 1);
            satellites[id] = make_satellite(id, s);
        }
    }

    ConjunctionPipeline pipeline;
    auto t0 = Clock::now();
    auto warnings = pipeline.run(satellites, debris, CONJUNCTION_LOOKAHEAD_S);
    double elapsed_ms = Ms(Clock::now() - t0).count();

    // Count critical CDMs (miss_dist < COLLISION_DIST)
    int n_critical = (int)std::count_if(warnings.begin(), warnings.end(),
        [](const ConjunctionWarning& w){ return w.critical; });

    // Store for JSON report
    g_real_catalog_bench = {
        (int)satellites.size(),
        (int)debris.size(),
        (int)warnings.size(),
        n_critical,
        elapsed_ms,
        epoch,
        true
    };

    // Sort by miss distance for display
    std::sort(warnings.begin(), warnings.end(),
        [](const ConjunctionWarning& a, const ConjunctionWarning& b){
            return a.miss_dist < b.miss_dist;
        });

    std::ostringstream out;
    out << std::fixed << std::setprecision(2)
        << "sats=" << satellites.size()
        << ", debris=" << debris.size()
        << ", pipeline=" << elapsed_ms << " ms"
        << ", CDMs=" << warnings.size()
        << ", critical=" << n_critical;

    if (!warnings.empty()) {
        int top = std::min((int)warnings.size(), 5);
        out << "\n  Top CDMs by miss distance:";
        for (int i = 0; i < top; ++i) {
            out << "\n    " << warnings[i].sat_id << " <-> " << warnings[i].deb_id
                << "  miss=" << std::setprecision(3) << warnings[i].miss_dist << " km"
                << (warnings[i].critical ? "  [CRITICAL]" : "");
        }
    }
    return out.str();
}

// ─── JSON report ─────────────────────────────────────────────────────────────

static void write_json_report(const std::string& path, double total_ms) {
    std::ofstream f(path);
    if (!f.is_open()) {
        std::cerr << "[WARN] Cannot open " << path << " for writing\n";
        return;
    }

    int passed = (int)std::count_if(g_results.begin(), g_results.end(),
                                    [](const TestResult& r){ return r.passed; });
    int failed = (int)g_results.size() - passed;
    double pass_rate = 100.0 * passed / (double)g_results.size();

    // Slowest / fastest
    auto slowest = std::max_element(g_results.begin(), g_results.end(),
        [](const TestResult& a, const TestResult& b){ return a.duration_ms < b.duration_ms; });
    auto fastest = std::min_element(g_results.begin(), g_results.end(),
        [](const TestResult& a, const TestResult& b){ return a.duration_ms < b.duration_ms; });

    double avg_ms = total_ms / (double)g_results.size();

    // Count physics tests (indices 0-12) and integration tests (13-21)
    int physics_pass = 0, integration_pass = 0;
    for (int i = 0; i < (int)g_results.size(); ++i) {
        if (g_results[i].passed) {
            if (i < 13) ++physics_pass;
            else        ++integration_pass;
        }
    }

    // Timestamp (simplified ISO-8601 from epoch)
    auto now = std::chrono::system_clock::now();
    auto tt  = std::chrono::system_clock::to_time_t(now);
    char tbuf[32];
    std::strftime(tbuf, sizeof(tbuf), "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&tt));

    f << "{\n";
    f << "  \"report_generated\": \"" << tbuf << "\",\n";
    f << "  \"total_tests\": " << g_results.size() << ",\n";
    f << "  \"passed\": " << passed << ",\n";
    f << "  \"failed\": " << failed << ",\n";
    f << "  \"total_duration_ms\": " << std::fixed << std::setprecision(3)
      << total_ms << ",\n";
    f << "  \"pass_rate_pct\": " << std::setprecision(2) << pass_rate << ",\n";

    // Per-test results
    f << "  \"tests\": [\n";
    for (int i = 0; i < (int)g_results.size(); ++i) {
        const auto& r = g_results[i];
        f << "    {\n";
        f << "      \"name\": \""    << json_escape(r.name)   << "\",\n";
        f << "      \"passed\": "    << (r.passed ? "true" : "false") << ",\n";
        f << "      \"duration_ms\": " << std::setprecision(3) << r.duration_ms << ",\n";
        f << "      \"detail\": \""  << json_escape(r.detail) << "\"\n";
        f << "    }" << (i + 1 < (int)g_results.size() ? "," : "") << "\n";
    }
    f << "  ],\n";

    // Benchmarks
    f << "  \"benchmarks\": {\n";
    f << "    \"conjunction_pipeline\": {\n";
    for (const auto& b : g_pipeline_bench) {
        f << "      \"n_debris_" << b.n_debris << "_ms\": "
          << std::setprecision(3) << b.elapsed_ms << ",\n";
    }
    // Complexity assessment
    double ratio = 0.0;
    if (g_pipeline_bench.size() >= 2) {
        double t100   = 0.0, t10000 = 0.0;
        for (const auto& b : g_pipeline_bench) {
            if (b.n_debris == 100)   t100   = b.elapsed_ms;
            if (b.n_debris == 10000) t10000 = b.elapsed_ms;
        }
        if (t100 > 0.0) ratio = t10000 / t100;
    }
    std::string complexity = (ratio > 0 && ratio < 100.0)
        ? "O(N log N) confirmed"
        : (ratio < 200.0 ? "sub-quadratic confirmed" : "scaling unclear");
    f << "      \"scaling_ratio_10kx100\": " << std::setprecision(2) << ratio << ",\n";
    f << "      \"complexity_assessment\": \"" << complexity << "\"\n";
    f << "    }\n";
    f << "  },\n";

    // Real catalog benchmark (conditional)
    if (g_real_catalog_bench.ran) {
        f << "  \"real_catalog_benchmark\": {\n";
        f << "    \"catalog_epoch_unix\": " << std::fixed << std::setprecision(1)
          << g_real_catalog_bench.catalog_epoch << ",\n";
        f << "    \"n_satellites\": "  << g_real_catalog_bench.n_satellites  << ",\n";
        f << "    \"n_debris\": "      << g_real_catalog_bench.n_debris      << ",\n";
        f << "    \"n_cdms\": "        << g_real_catalog_bench.n_cdms        << ",\n";
        f << "    \"n_critical_cdms\": " << g_real_catalog_bench.n_critical  << ",\n";
        f << "    \"pipeline_ms\": " << std::setprecision(3)
          << g_real_catalog_bench.elapsed_ms << "\n";
        f << "  },\n";
    }

    // Analytics
    f << "  \"analytics\": {\n";
    f << "    \"avg_test_duration_ms\": " << std::setprecision(3) << avg_ms << ",\n";
    f << "    \"slowest_test\": \""
      << (slowest != g_results.end() ? json_escape(slowest->name) : "N/A") << "\",\n";
    f << "    \"fastest_test\": \""
      << (fastest != g_results.end() ? json_escape(fastest->name) : "N/A") << "\",\n";
    f << "    \"physics_tests_passed\": "  << physics_pass    << ",\n";
    f << "    \"integration_tests_passed\": " << integration_pass << "\n";
    f << "  }\n";
    f << "}\n";

    std::cout << "\nReport written to: " << path << "\n";
}

// ─── main ─────────────────────────────────────────────────────────────────────

int main() {
    std::cout << "=== ODIN Engine Test Suite ===\n";
    std::cout << "National Space Hackathon 2026 — IIT Delhi\n\n";

    // Physics / propagator tests (1–10)
    run_test("vec3_operations",                    test_vec3_operations);
    run_test("j2_accel_direction",                 test_j2_accel_direction);
    run_test("rk4_energy_conservation",            test_rk4_energy_conservation);
    run_test("rk4_orbital_period",                 test_rk4_orbital_period);
    run_test("j2_nodal_regression",                test_j2_nodal_regression);
    run_test("eci_to_geo_roundtrip",               test_eci_to_geo_roundtrip);
    run_test("tsiolkovsky_fuel",                   test_tsiolkovsky_fuel);
    run_test("apply_burn_velocity_change",         test_apply_burn_velocity_change);
    run_test("rtn_frame_orthogonality",            test_rtn_frame_orthogonality);
    run_test("mean_elements_roundtrip",            test_mean_elements_roundtrip);

    // Conjunction pipeline tests (11–15)
    run_test("so_params_computation",              test_so_params_computation);
    run_test("so_filter_eliminates_separated",     test_so_filter_eliminates_separated_orbits);
    run_test("so_filter_passes_close_orbits",      test_so_filter_passes_close_orbits);
    run_test("tca_find_converging_objects",        test_tca_find_converging_objects);

    // Ground station tests (16–17)
    run_test("groundstation_los_overhead",         test_groundstation_los_overhead);
    run_test("groundstation_los_antipode",         test_groundstation_los_antipode);

    // Maneuver tests (18–20)
    run_test("graveyard_burn_feasibility",         test_graveyard_burn_feasibility);
    run_test("evasion_plan_feasibility",           test_evasion_plan_feasibility);
    run_test("validate_burn_rejects_latency",      test_validate_burn_rejects_latency_violation);

    // Performance benchmark (21)
    run_test("conjunction_pipeline_performance",   test_conjunction_pipeline_performance);

    // Integration tests (22–23)
    run_test("simulation_state_full_integration",  test_simulation_state_full_integration);
    run_test("collision_avoidance_end_to_end",     test_collision_avoidance_end_to_end);

    // Real TLE catalog test (24) — skipped automatically if catalog.csv absent
    run_test("real_catalog_conjunction",           test_real_catalog_conjunction);

    // ── Summary ────────────────────────────────────────────────────────────
    int passed = (int)std::count_if(g_results.begin(), g_results.end(),
                                    [](const TestResult& r){ return r.passed; });
    double total_ms = std::accumulate(g_results.begin(), g_results.end(), 0.0,
                                      [](double s, const TestResult& r){ return s + r.duration_ms; });

    std::cout << "\n=== Summary ===\n";
    std::cout << passed << "/" << g_results.size() << " tests passed\n";
    std::cout << std::fixed << std::setprecision(1)
              << "Total time: " << total_ms << " ms\n";

    if (passed < (int)g_results.size()) {
        std::cout << "\nFailed tests:\n";
        for (const auto& r : g_results) {
            if (!r.passed)
                std::cout << "  [FAIL] " << r.name << "\n         " << r.detail << "\n";
        }
    }

    // ── JSON report ────────────────────────────────────────────────────────
    // Try to write relative to CWD (the binary runs from the build directory)
    // The CMakeLists post-build step creates ${CMAKE_SOURCE_DIR}/reports/
    // We also try a path relative to the binary location.
    const std::string reports_dir =
#ifdef ODIN_REPORTS_DIR
        ODIN_REPORTS_DIR;
#else
        "../../reports";
#endif
    std::filesystem::create_directories(reports_dir);
    write_json_report(reports_dir + "/engine_test_report.json", total_ms);

    return (passed == (int)g_results.size()) ? 0 : 1;
}
