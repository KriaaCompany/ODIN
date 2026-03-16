#pragma once
#include "types.hpp"
#include <vector>

namespace odin {

// Acceleration due to J2 perturbation, km/s²
Vec3 accel_j2(const Vec3& r);

// Full acceleration (gravity + J2), km/s²
Vec3 total_accel(const Vec3& r);

// Single RK4 step (fixed dt seconds)
State6 rk4_step(const State6& s, double dt);

// Propagate from s for total_dt seconds (uses RK4_DT steps internally)
State6 propagate(State6 s, double total_dt);

// Propagate and record trajectory at interval_s spacing (for TCA search)
std::vector<State6> propagate_trace(State6 s, double total_dt, double interval_s);

// ECI → geographic (lat deg, lon deg, alt km)
void eci_to_geo(const Vec3& r, double epoch_unix, double& lat_deg, double& lon_deg, double& alt_km);

// RTN frame: returns rotation matrix columns [R, T, N] in ECI
// deltaV in ECI = M * deltaV_rtn
struct RTNMatrix { Vec3 R, T, N; };
RTNMatrix rtn_frame(const State6& s);

// Apply impulsive burn; updates velocity only (impulse approximation)
// Returns fuel consumed (kg)
double apply_burn(SatelliteState& sat, const Vec3& dv_eci);

// Tsiolkovsky fuel consumption for given dv (km/s) and current mass
double fuel_consumed(double dv_kms, double current_mass_kg);

// Hohmann-like recovery: compute ΔV to return to nominal slot within max_time_s
// Returns burn in ECI frame (km/s), 0-vector if already in slot
Vec3 recovery_dv(const SatelliteState& sat, double max_time_s = 3600.0);

} // namespace odin
