#include "maneuver.hpp"
#include "propagator.hpp"
#include "groundstation.hpp"
#include <cmath>
#include <algorithm>

namespace odin {

EvasionPlan plan_evasion(const SatelliteState& sat,
                          const ConjunctionWarning& cdm) {
    EvasionPlan plan;

    double time_to_tca = cdm.tca - sat.state.t;
    if (time_to_tca < SIGNAL_LATENCY_S) {
        plan.reason = "TCA too soon (< SIGNAL_LATENCY_S signal latency)";
        return plan;
    }

    // Burn must occur at least 10s from now (signal latency)
    double burn_time = sat.state.t + SIGNAL_LATENCY_S;
    // Also respect cooldown
    if (sat.last_burn_t > 0 && (burn_time - sat.last_burn_t) < COOLDOWN)
        burn_time = sat.last_burn_t + COOLDOWN;

    if (burn_time >= cdm.tca - MIN_BURN_LEAD_S) {
        plan.reason = "Insufficient time before TCA after cooldown/latency";
        return plan;
    }

    // Propagate satellite to burn time
    double dt_to_burn = burn_time - sat.state.t;
    State6 state_at_burn = propagate(sat.state, dt_to_burn);

    // Determine evasion direction: prograde/retrograde (T in RTN)
    // A prograde burn raises apogee (increases period → satellite arrives late at crossing)
    // Retrograde burn lowers perigee (decreases period → satellite arrives early)
    // We prefer the smaller |dv| option.
    RTNMatrix rtn = rtn_frame(state_at_burn);

    // Desired standoff: push miss distance to > 5 km (50× collision threshold)
    double required_standoff_km = EVASION_STANDOFF_KM;
    double current_miss = cdm.miss_dist;
    if (current_miss >= required_standoff_km) {
        plan.reason = "Already safe (> 5 km miss distance)";
        return plan;
    }

    double n = std::sqrt(MU / std::pow(state_at_burn.r.norm(), 3));  // mean motion

    // CW equations: delta_x ≈ 2*dv_T / n over one orbital period
    // We want delta_x at TCA ≈ required_standoff_km
    double dv_T = (required_standoff_km - current_miss) * n / 2.0;

    // Clamp to MAX_DV
    dv_T = std::copysign(std::min(std::abs(dv_T), MAX_DV), dv_T);

    Vec3 dv_eci = rtn.T * dv_T;

    // Check fuel
    double m_wet = DRY_MASS + sat.fuel_kg;
    double dm    = fuel_consumed(dv_eci.norm(), m_wet);
    if (dm > sat.fuel_kg * MAX_EVASION_FUEL_FRAC) {
        plan.reason = "Insufficient fuel for evasion";
        return plan;
    }

    plan.evasion = { "EVASION_1", burn_time, dv_eci, false };

    // Recovery burn: schedule ~1 orbital period after evasion
    // Apply equal and opposite burn to return to nominal orbit
    double period = 2.0 * M_PI / n;  // seconds
    double recovery_time = burn_time + period;

    // Ensure recovery respects cooldown
    if (recovery_time - burn_time < COOLDOWN)
        recovery_time = burn_time + COOLDOWN;

    // Recovery dV (approximately equal and opposite in transverse)
    Vec3 dv_recovery_eci = rtn.T * (-dv_T);
    plan.recovery = { "RECOVERY_1", recovery_time, dv_recovery_eci, false };

    plan.feasible = true;
    return plan;
}

ScheduledBurn plan_graveyard(const SatelliteState& sat) {
    // Raise apogee by 25 km: prograde burn
    double a = sat.state.r.norm();  // approximate SMA (circular orbit approx)
    double n = std::sqrt(MU / (a * a * a));

    // Vis-viva: Δv for Hohmann apogee raise by Δh = 25 km
    double dh = GRAVEYARD_RAISE_KM;
    double dv_T = n * dh / 2.0;
    dv_T = std::min(dv_T, MAX_DV);

    RTNMatrix rtn = rtn_frame(sat.state);
    Vec3 dv_eci   = rtn.T * dv_T;

    double burn_time = sat.state.t + std::max(SIGNAL_LATENCY_S,
        (sat.last_burn_t > 0) ? (sat.last_burn_t + COOLDOWN - sat.state.t) : SIGNAL_LATENCY_S);

    return { "GRAVEYARD", burn_time, dv_eci, false };
}

ValidationResult validate_burn(const SatelliteState& sat,
                                 const ScheduledBurn& burn,
                                 double current_time) {
    ValidationResult r;

    // Latency check
    if (burn.burn_time < current_time + SIGNAL_LATENCY_S) {
        r.reason = "Burn scheduled before signal latency (t + SIGNAL_LATENCY_S)";
        return r;
    }

    // Cooldown check
    r.cooldown = (sat.last_burn_t < 0 ||
                  burn.burn_time - sat.last_burn_t >= COOLDOWN);
    if (!r.cooldown) {
        r.reason = "Thruster cooldown not elapsed";
        return r;
    }

    // ΔV magnitude check
    if (burn.delta_v.norm() > MAX_DV) {
        r.reason = "ΔV exceeds 15 m/s limit";
        return r;
    }

    // LOS check at burn time
    State6 state_at_burn = propagate(sat.state, burn.burn_time - sat.state.t);
    r.los = any_station_los(state_at_burn.r, burn.burn_time);
    if (!r.los) {
        r.reason = "No ground station LOS at burn time";
        return r;
    }

    // Fuel check
    double m_wet = DRY_MASS + sat.fuel_kg;
    double dm    = fuel_consumed(burn.delta_v.norm(), m_wet);
    r.fuel = (dm <= sat.fuel_kg);
    if (!r.fuel) {
        r.reason = "Insufficient fuel";
        return r;
    }

    r.mass_after_kg = sat.fuel_kg - dm;
    r.valid = true;
    return r;
}

} // namespace odin
