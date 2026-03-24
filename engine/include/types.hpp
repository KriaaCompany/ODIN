#pragma once
#include <string>
#include <vector>
#include <array>
#include <cmath>

namespace odin {

// ── Physics / spacecraft ──────────────────────────────────────────────────
constexpr double MU            = 398600.4418; // km³/s²  Earth gravitational parameter
constexpr double R_E           = 6378.137;    // km      Earth equatorial radius
constexpr double J2            = 1.08263e-3;  // —       second zonal harmonic
constexpr double J3            = -2.53265e-6; // —       third zonal harmonic (dominant odd term)
constexpr double G0_KMS        = 9.80665e-3;  // km/s²   standard gravity
constexpr double ISP           = 300.0;       // s       specific impulse
constexpr double DRY_MASS      = 500.0;       // kg      satellite dry mass
constexpr double INIT_FUEL     = 50.0;        // kg      initial propellant mass
constexpr double MAX_DV        = 0.015;       // km/s    maximum ΔV per burn (15 m/s)
constexpr double COOLDOWN      = 600.0;       // s       thruster cooldown between burns
constexpr double COLLISION_DIST= 0.100;       // km      conjunction collision threshold (100 m)
constexpr double SLOT_RADIUS   = 10.0;        // km      station-keeping box radius
constexpr double RK4_DT        = 10.0;        // s       nominal RK4 integration step
constexpr double EOL_FUEL_FRAC = 0.05;        // —       end-of-life fuel fraction threshold (5%)

// ── Astronomy / time ──────────────────────────────────────────────────────
constexpr double SECONDS_PER_DAY        = 86400.0;        // s/day
constexpr double UNIX_EPOCH_JD          = 2440587.5;      // JD of 1970-01-01 00:00:00 UTC
constexpr double J2000_EPOCH_JD         = 2451545.0;      // JD of J2000.0 epoch
constexpr double JULIAN_CENTURY_DAYS    = 36525.0;        // days per Julian century
constexpr double GMST_J2000_DEG         = 280.46061837;   // deg  GMST at J2000 epoch
constexpr double EARTH_ROT_RATE_DEG_DAY = 360.98564736629;// deg/day  Earth rotation rate
constexpr double GMST_QUAD_COEFF        = 0.000387933;    // deg/century²  GMST quadratic term
constexpr double GMST_CUBIC_DENOM       = 38710000.0;     // century³      GMST cubic denominator
constexpr double DEG_PER_REV            = 360.0;          // deg
constexpr double DEG_TO_RAD             = M_PI / 180.0;
constexpr double RAD_TO_DEG             = 180.0 / M_PI;

// ── Numerical tolerances ──────────────────────────────────────────────────
constexpr double INTEGRATION_EPS   = 1e-9;  // s   integration loop termination guard
constexpr double NEAR_ZERO_EPS     = 1e-10; // —   near-zero check for orbital element vectors

// ── Conjunction pipeline ──────────────────────────────────────────────────
constexpr double SO_FILTER_BUFFER_KM      = 1.5;     // km  conservative SO-filter safety buffer (Table 4)
constexpr double MOID_SMA_DIFF_LIMIT_KM   = 200.0;   // km  fast-reject if SMA difference exceeds this
constexpr double MOID_INCL_DIFF_LIMIT_RAD = 0.1;     // rad (~6°) fast-reject on inclination difference
constexpr double MOID_PASS_THRESHOLD_KM   = 50.0;    // km  pass pair to TCA stage if MOID < this
constexpr double CDM_REPORT_THRESHOLD_KM  = 5.0;     // km  report conjunction if miss distance < this
constexpr int    TCA_REFINE_ITERATIONS    = 40;       // golden-section search iterations
constexpr double KDTREE_SEARCH_MARGIN_KM  = 500.0;   // km  added to sat altitude for k-d tree query
constexpr double CONJUNCTION_LOOKAHEAD_S  = 86400.0; // s   24-hour conjunction lookahead window

// ── Maneuver planning ─────────────────────────────────────────────────────
constexpr double SIGNAL_LATENCY_S      = 10.0;  // s   ground-to-sat command latency
constexpr double MIN_BURN_LEAD_S       = 30.0;  // s   minimum lead time before TCA for a burn
constexpr double MISS_TARGET_KM        = 0.150; // km  target miss distance (150m, 50m margin over 100m)
constexpr double EVASION_STANDOFF_KM   = 5.0;   // km  target miss distance for CW fallback
constexpr double MAX_EVASION_FUEL_FRAC = 0.9;   // —   max fraction of remaining fuel for single evasion
constexpr double GRAVEYARD_RAISE_KM    = 25.0;  // km  apogee raise for graveyard orbit maneuver
constexpr double J2_PRECESSION_FACTOR  = 1.25;  // —   (5/4) coefficient in J2 apsidal precession eq.
constexpr double STM_EPSILON           = 1e-6;  // km/s  finite-difference step for STM (1 mm/s)
constexpr double MIN_BURN_DV           = 1e-5;  // km/s  skip burns below 1 cm/s
constexpr int    MAX_BURN_EPOCHS       = 3;     // try k=1..3 orbital periods before TCA

// ── KNN search ────────────────────────────────────────────────────────────
constexpr double KNN_INIT_RADIUS_KM = 100.0; // km  starting radius for doubling KNN search
constexpr double KNN_MAX_RADIUS_KM  = 1e7;   // km  maximum radius for KNN search

struct Vec3 {
    double x = 0, y = 0, z = 0;
    Vec3 operator+(const Vec3& o) const { return {x+o.x, y+o.y, z+o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x-o.x, y-o.y, z-o.z}; }
    Vec3 operator*(double s)      const { return {x*s, y*s, z*s}; }
    Vec3& operator+=(const Vec3& o){ x+=o.x; y+=o.y; z+=o.z; return *this; }
    double dot(const Vec3& o) const { return x*o.x + y*o.y + z*o.z; }
    double norm2() const { return x*x + y*y + z*z; }
    double norm()  const { return std::sqrt(norm2()); }
    Vec3 normalized() const { double n=norm(); return {x/n, y/n, z/n}; }
    Vec3 cross(const Vec3& o) const {
        return {y*o.z - z*o.y, z*o.x - x*o.z, x*o.y - y*o.x};
    }
};

// 6D state: position (km) + velocity (km/s), ECI J2000
struct State6 {
    Vec3 r, v;
    double t = 0.0;  // epoch, Unix seconds
    State6 operator+(const State6& o) const { return {r+o.r, v+o.v, t}; }
    State6 operator*(double s) const { return {r*s, v*s, 0}; }
};

// Orbital elements (mean, used for SO-filter)
struct MeanElements {
    double a;        // semi-major axis, km
    double e;        // eccentricity
    double i;        // inclination, rad
    double omega;    // argument of perigee, rad
    double Omega;    // RAAN, rad
    double M;        // mean anomaly, rad
};

// SO-filter precomputed parameters per object
struct SOParams {
    double a_mean, i_mean;
    double ef;               // frozen eccentricity
    double ep;               // proper eccentricity (Cook's circle radius)
    double alpha;            // initial phase angle, rad
    double k_rate;           // J2 precession rate, rad/s (dimensionless time)
    // Updated per tick window:
    double r_min_short = 0;  // km
    double r_max_short = 0;  // km
    double buffer = 1.5;     // km (conservative default from Table 4)
    bool valid = false;
};

struct ScheduledBurn {
    std::string burn_id;
    double burn_time;    // Unix seconds
    Vec3 delta_v;        // km/s, ECI frame
    bool executed = false;
};

struct SatelliteState {
    std::string id;
    State6 state;
    double fuel_kg       = INIT_FUEL;
    double last_burn_t   = -1e18;    // Unix seconds
    State6 nominal_slot;              // ideal unperturbed slot
    bool eol_flagged     = false;
    bool in_maneuver     = false;
    std::vector<ScheduledBurn> pending_burns;
    SOParams so;
    // Uptime tracking: cumulative seconds in-slot vs total simulated
    double uptime_in_slot_s   = 0.0;
    double uptime_total_s     = 0.0;
    // Fuel accounting (§10)
    double total_dv_consumed  = 0.0;  // km/s cumulative
    int    burn_count         = 0;
};

struct DebrisState {
    std::string id;
    State6 state;
    SOParams so;
};

struct ConjunctionWarning {
    std::string sat_id, deb_id;
    double tca;           // Unix seconds
    double miss_dist;     // km
    Vec3   rel_pos;       // at TCA, km
    bool   critical;      // miss_dist < COLLISION_DIST
    bool   maneuver_scheduled = false;
};

// Python-facing result types (pybind11 exported)
struct TelemetryObject {
    std::string id, type;
    double rx, ry, rz, vx, vy, vz;
};

struct TelemetryBatchCpp {
    double timestamp;
    std::vector<TelemetryObject> objects;
};

struct TelemetryResult {
    int processed_count;
    int active_cdm_warnings;
};

struct BurnCommand {
    std::string burn_id;
    double burn_time;
    double dvx, dvy, dvz;  // km/s ECI
};

struct ManeuverRequest {
    std::string satellite_id;
    std::vector<BurnCommand> burns;
};

struct ManeuverResult {
    bool accepted = false;
    bool ground_station_los = false;
    bool sufficient_fuel = false;
    double projected_mass_remaining_kg = 0;
    std::string rejection_reason;
};

struct StepResult {
    double new_timestamp;
    int collisions_detected;
    int maneuvers_executed;
};

struct SatSnapshot {
    std::string id, status;
    double lat, lon, fuel_kg, alt_km;
    double rx = 0, ry = 0, rz = 0;  // ECI position km
    double vx = 0, vy = 0, vz = 0;  // ECI velocity km/s
    double uptime_pct = 100.0;       // % time within 10 km nominal slot
};

struct DebrisSnap {
    std::string id;
    double lat, lon, alt_km;
};

struct SnapshotData {
    double timestamp;
    std::vector<SatSnapshot> satellites;
    std::vector<DebrisSnap>  debris;
};

struct CDMEntry {
    std::string sat_id, deb_id;
    double tca_unix;       // Unix seconds
    double tca_minutes;    // minutes from now (positive = future)
    double miss_dist_km;
    double rel_x, rel_y, rel_z;  // relative position at TCA, km
    bool   critical;
};

struct BurnEntry {
    std::string sat_id;
    std::string burn_id;
    double burn_time_unix;   // Unix seconds
    bool   executed;
};

} // namespace odin
