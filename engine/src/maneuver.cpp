#include "maneuver.hpp"
#include "propagator.hpp"
#include "groundstation.hpp"
#include <cmath>
#include <algorithm>
#include <limits>

namespace odin {

// ── B-plane (§2) ──────────────────────────────────────────────────────────

BPlane compute_bplane(const Vec3& dr, const Vec3& dv) {
    BPlane bp;
    bp.t_hat = dv.normalized();

    Vec3 z_eci = {0.0, 0.0, 1.0};
    Vec3 xi_raw = dv.cross(z_eci);
    double xi_mag = xi_raw.norm();
    if (xi_mag < NEAR_ZERO_EPS) {
        // Relative velocity nearly along z — fallback to x-axis
        z_eci = {1.0, 0.0, 0.0};
        xi_raw = dv.cross(z_eci);
        xi_mag = xi_raw.norm();
    }
    bp.xi_hat  = xi_raw * (1.0 / xi_mag);
    bp.eta_hat = bp.t_hat.cross(bp.xi_hat);

    // Miss vector: remove component along relative velocity
    Vec3 b = dr - bp.t_hat * dr.dot(bp.t_hat);
    bp.b_xi     = b.dot(bp.xi_hat);
    bp.b_eta    = b.dot(bp.eta_hat);
    bp.miss_dist = b.norm();
    return bp;
}

// ── STM finite differencing (§6.2) ───────────────────────────────────────
// Returns Φ_rv: 3×3 matrix (stored as 3 column Vec3) mapping dv at burn time
// to dr at TCA. Each column = partial dr/dv_i.

struct Phi3x3 { Vec3 col[3]; };

static Phi3x3 compute_stm_rv(const State6& sat_at_burn, double dt_to_tca) {
    Phi3x3 phi;
    for (int i = 0; i < 3; ++i) {
        State6 plus  = sat_at_burn;
        State6 minus = sat_at_burn;
        // Perturb velocity component i by ±ε
        double* vp[3] = {&plus.v.x,  &plus.v.y,  &plus.v.z};
        double* vm[3] = {&minus.v.x, &minus.v.y, &minus.v.z};
        *vp[i] += STM_EPSILON;
        *vm[i] -= STM_EPSILON;

        State6 rp = propagate(plus,  dt_to_tca);
        State6 rm = propagate(minus, dt_to_tca);

        phi.col[i] = (rp.r - rm.r) * (1.0 / (2.0 * STM_EPSILON));
    }
    return phi;
}

// ── Gonzalo STM evasion (§6.3–6.6) ──────────────────────────────────────

// Compute minimum-norm ΔV for a given burn epoch.
// Returns ΔV in ECI (km/s), or zero-vector if degenerate.
static Vec3 gonzalo_min_norm_dv(const State6& sat_at_burn,
                                 const State6& deb_at_tca,
                                 const State6& sat_nominal_at_tca,
                                 double dt_to_tca,
                                 double& sigma_max_out) {
    // 1. Compute STM: Φ_rv maps dv → dr at TCA
    Phi3x3 phi = compute_stm_rv(sat_at_burn, dt_to_tca);

    // 2. Propagate satellite (unperturbed) to TCA to get nominal miss
    State6 sat_at_tca = propagate(sat_at_burn, dt_to_tca);
    Vec3 dr = sat_at_tca.r - deb_at_tca.r;
    Vec3 dv_rel = sat_at_tca.v - deb_at_tca.v;

    // 3. B-plane at TCA
    BPlane bp = compute_bplane(dr, dv_rel);

    if (bp.miss_dist >= MISS_TARGET_KM) {
        sigma_max_out = 0;
        return {0, 0, 0}; // already safe
    }

    // 4. B-plane sensitivity T (2×3): maps dv_ECI to [dξ, dη]
    Vec3 T0 = {bp.xi_hat.dot(phi.col[0]),  bp.xi_hat.dot(phi.col[1]),  bp.xi_hat.dot(phi.col[2])};
    Vec3 T1 = {bp.eta_hat.dot(phi.col[0]), bp.eta_hat.dot(phi.col[1]), bp.eta_hat.dot(phi.col[2])};

    // 5. σ_max(T) — max singular value of 2×3 matrix
    //    = sqrt(max eigenvalue of TTᵀ)
    double tt00 = T0.dot(T0);
    double tt01 = T0.dot(T1);
    double tt11 = T1.dot(T1);
    double trace = tt00 + tt11;
    double disc  = std::sqrt(std::max(0.0,
        (tt00 - tt11) * (tt00 - tt11) + 4.0 * tt01 * tt01));
    double lambda_max = (trace + disc) / 2.0;
    sigma_max_out = std::sqrt(std::max(0.0, lambda_max));

    if (sigma_max_out < NEAR_ZERO_EPS) {
        return {0, 0, 0}; // degenerate — no leverage
    }

    // 6. Required B-plane displacement: scale miss vector outward to 150m
    double scale = MISS_TARGET_KM / bp.miss_dist;
    double db_xi  = bp.b_xi  * (scale - 1.0);
    double db_eta = bp.b_eta * (scale - 1.0);

    // 7. Pseudoinverse: ΔV* = Tᵀ · (TTᵀ)⁻¹ · Δb
    double det = tt00 * tt11 - tt01 * tt01;
    if (std::abs(det) < NEAR_ZERO_EPS * NEAR_ZERO_EPS) {
        return {0, 0, 0}; // singular
    }
    double inv0 = ( tt11 * db_xi - tt01 * db_eta) / det;
    double inv1 = (-tt01 * db_xi + tt00 * db_eta) / det;

    // ΔV = Tᵀ · [inv0, inv1]  (T rows are T0, T1; Tᵀ columns are T0, T1)
    return T0 * inv0 + T1 * inv1;
}


EvasionPlan plan_evasion_gonzalo(const SatelliteState& sat,
                                  const ConjunctionWarning& cdm,
                                  const DebrisState& deb) {
    EvasionPlan plan;

    double time_to_tca = cdm.tca - sat.state.t;
    if (time_to_tca < SIGNAL_LATENCY_S) {
        plan.reason = "TCA too soon (< signal latency)";
        return plan;
    }

    // Earliest possible burn time (latency + cooldown)
    double t_earliest = sat.state.t + SIGNAL_LATENCY_S;
    if (sat.last_burn_t > 0 && (t_earliest - sat.last_burn_t) < COOLDOWN)
        t_earliest = sat.last_burn_t + COOLDOWN;

    if (t_earliest >= cdm.tca - MIN_BURN_LEAD_S) {
        plan.reason = "Insufficient time before TCA after cooldown/latency";
        return plan;
    }

    // Propagate debris to TCA (needed for B-plane)
    State6 deb_at_tca = propagate(deb.state, cdm.tca - deb.state.t);

    // §6.6: Try burn epochs at k * T_orbit before TCA (k=1,2,3)
    double r_mag = sat.state.r.norm();
    double n     = std::sqrt(MU / (r_mag * r_mag * r_mag));
    double T_orb = 2.0 * M_PI / n;

    Vec3   best_dv      = {0, 0, 0};
    double best_sigma    = -1;
    double best_burn_t   = 0;
    State6 best_burn_state;

    for (int k = 1; k <= MAX_BURN_EPOCHS; ++k) {
        double t_burn_candidate = cdm.tca - k * T_orb;

        // Must be after earliest possible burn
        if (t_burn_candidate < t_earliest)
            t_burn_candidate = t_earliest;

        // Must be before TCA with lead time
        if (t_burn_candidate >= cdm.tca - MIN_BURN_LEAD_S)
            continue;

        // Propagate satellite to burn time
        double dt_sat_to_burn = t_burn_candidate - sat.state.t;
        if (dt_sat_to_burn < 0) continue;
        State6 sat_at_burn = propagate(sat.state, dt_sat_to_burn);

        // Check LOS at burn time
        if (!any_station_los(sat_at_burn.r, t_burn_candidate))
            continue;

        double dt_to_tca = cdm.tca - t_burn_candidate;
        double sigma_max = 0;
        Vec3 dv = gonzalo_min_norm_dv(sat_at_burn, deb_at_tca,
                                       sat_at_burn, dt_to_tca, sigma_max);

        if (sigma_max > best_sigma && dv.norm() > MIN_BURN_DV) {
            best_dv         = dv;
            best_sigma      = sigma_max;
            best_burn_t     = t_burn_candidate;
            best_burn_state = sat_at_burn;
        }
    }

    // Also try the earliest available time (forced burn)
    {
        double dt_sat_to_burn = t_earliest - sat.state.t;
        State6 sat_at_burn = propagate(sat.state, dt_sat_to_burn);
        if (any_station_los(sat_at_burn.r, t_earliest)) {
            double dt_to_tca = cdm.tca - t_earliest;
            double sigma_max = 0;
            Vec3 dv = gonzalo_min_norm_dv(sat_at_burn, deb_at_tca,
                                           sat_at_burn, dt_to_tca, sigma_max);
            if (sigma_max > best_sigma && dv.norm() > MIN_BURN_DV) {
                best_dv         = dv;
                best_sigma      = sigma_max;
                best_burn_t     = t_earliest;
                best_burn_state = sat_at_burn;
            }
        }
    }

    if (best_sigma <= 0 || best_dv.norm() < MIN_BURN_DV) {
        plan.reason = "STM degenerate or burn below threshold";
        return plan;
    }

    // Clamp to MAX_DV
    double dv_mag = best_dv.norm();
    if (dv_mag > MAX_DV) {
        best_dv = best_dv * (MAX_DV / dv_mag);
        dv_mag = MAX_DV;
    }

    // Check fuel feasibility for evasion + estimated recovery
    double m_wet = DRY_MASS + sat.fuel_kg;
    double dm_evasion = fuel_consumed(dv_mag, m_wet);
    // Estimate recovery ΔV ≈ evasion ΔV (first-order for near-circular orbits)
    double dm_recovery = fuel_consumed(dv_mag, m_wet - dm_evasion);
    if (dm_evasion + dm_recovery > sat.fuel_kg * MAX_EVASION_FUEL_FRAC) {
        plan.reason = "Insufficient fuel for evasion + recovery";
        return plan;
    }

    plan.evasion = {"EVASION_STM", best_burn_t, best_dv, false};
    plan.dv_total_kms = dv_mag;

    // §8: Phasing orbit recovery — project evasion dV onto tangential direction
    RTNMatrix rtn = rtn_frame(best_burn_state);
    double dv_T_component = best_dv.dot(rtn.T);
    double t_after_tca = cdm.tca + std::max(COOLDOWN, 60.0); // safety margin
    plan_recovery_phasing(plan, sat, t_after_tca, dv_T_component);

    plan.feasible = true;
    return plan;
}

// ── CW fallback ──────────────────────────────────────────────────────────

EvasionPlan plan_evasion_cw(const SatelliteState& sat,
                             const ConjunctionWarning& cdm) {
    EvasionPlan plan;

    double time_to_tca = cdm.tca - sat.state.t;
    if (time_to_tca < SIGNAL_LATENCY_S) {
        plan.reason = "TCA too soon";
        return plan;
    }

    double burn_time = sat.state.t + SIGNAL_LATENCY_S;
    if (sat.last_burn_t > 0 && (burn_time - sat.last_burn_t) < COOLDOWN)
        burn_time = sat.last_burn_t + COOLDOWN;

    if (burn_time >= cdm.tca - MIN_BURN_LEAD_S) {
        plan.reason = "Insufficient time before TCA";
        return plan;
    }

    State6 state_at_burn = propagate(sat.state, burn_time - sat.state.t);
    RTNMatrix rtn = rtn_frame(state_at_burn);

    double current_miss = cdm.miss_dist;
    if (current_miss >= MISS_TARGET_KM) {
        plan.reason = "Already safe";
        return plan;
    }

    double n = std::sqrt(MU / std::pow(state_at_burn.r.norm(), 3));
    double dv_T = (MISS_TARGET_KM - current_miss) * n / 2.0;
    dv_T = std::copysign(std::min(std::abs(dv_T), MAX_DV), dv_T);

    Vec3 dv_eci = rtn.T * dv_T;
    double dv_mag = dv_eci.norm();

    double m_wet = DRY_MASS + sat.fuel_kg;
    double dm = fuel_consumed(dv_mag, m_wet);
    if (dm > sat.fuel_kg * MAX_EVASION_FUEL_FRAC) {
        plan.reason = "Insufficient fuel";
        return plan;
    }

    plan.evasion = {"EVASION_CW", burn_time, dv_eci, false};
    plan.dv_total_kms = dv_mag;

    // Recovery: equal-opposite after 1 orbital period
    double period = 2.0 * M_PI / n;
    double recovery_time = burn_time + period;
    if (recovery_time - burn_time < COOLDOWN)
        recovery_time = burn_time + COOLDOWN;

    plan.recovery = {"RECOVERY_CW", recovery_time, rtn.T * (-dv_T), false};
    plan.dv_total_kms += dv_mag;

    plan.feasible = true;
    return plan;
}

// ── Phasing orbit recovery (§8) ──────────────────────────────────────────

void plan_recovery_phasing(EvasionPlan& plan,
                            const SatelliteState& sat,
                            double t_after_tca,
                            double evasion_dv_t) {
    double r_current = sat.state.r.norm();
    double n = std::sqrt(MU / (r_current * r_current * r_current));
    double T_orb = 2.0 * M_PI / n;
    double v_circ = std::sqrt(MU / r_current);

    // §8.2: evasion changed SMA by Δa ≈ 2*dv_T/n (from vis-viva for circular)
    double da = 2.0 * evasion_dv_t / n;
    double a_post_evasion = r_current + da;

    // Drift rate (§8.1): drift_rate ≈ -3/2 * n * (Δa/a)
    double drift_per_orbit = -1.5 * n * (da / r_current) * T_orb * r_current; // km

    // Use N=1 orbit recovery (§8.4: uptime outweighs fuel for small offsets)
    int N = 1;
    // If recovery burn would exceed MAX_DV, use N=2
    double dv_recovery_est = std::abs(evasion_dv_t); // first-order estimate
    if (dv_recovery_est > MAX_DV * 0.8) N = 2;

    // §8.3: Burn 1 — phasing burn
    // Required: return to nominal slot in N orbits
    // Phase angle to recover ≈ drift_per_orbit * N (but we simplify for near-circular)
    // For recovery: undo the SMA change by applying ≈ -evasion_dv_T / N
    double dv_phase = -evasion_dv_t / N;
    dv_phase = std::copysign(std::min(std::abs(dv_phase), MAX_DV), dv_phase);

    double t_recovery1 = t_after_tca;
    if (sat.last_burn_t > 0 && (t_recovery1 - sat.last_burn_t) < COOLDOWN)
        t_recovery1 = sat.last_burn_t + COOLDOWN;
    // Also ensure cooldown from evasion burn
    if (t_recovery1 - plan.evasion.burn_time < COOLDOWN)
        t_recovery1 = plan.evasion.burn_time + COOLDOWN;

    RTNMatrix rtn = rtn_frame(sat.state);
    plan.recovery = {"RECOVERY_1", t_recovery1, rtn.T * dv_phase, false};
    plan.dv_total_kms += std::abs(dv_phase);

    // §8.3: Burn 2 — circularization after N orbits
    double T_phase = 2.0 * M_PI / std::sqrt(MU / std::pow(r_current + da * (1.0 - 1.0/N), 3));
    double t_recovery2 = t_recovery1 + N * T_phase;
    if (t_recovery2 - t_recovery1 < COOLDOWN)
        t_recovery2 = t_recovery1 + COOLDOWN;

    // Remaining SMA correction
    double dv_circ = -evasion_dv_t * (1.0 - 1.0 / N);
    dv_circ = std::copysign(std::min(std::abs(dv_circ), MAX_DV), dv_circ);

    if (std::abs(dv_circ) > MIN_BURN_DV) {
        plan.recovery2 = {"RECOVERY_2", t_recovery2, rtn.T * dv_circ, false};
        plan.has_recovery2 = true;
        plan.dv_total_kms += std::abs(dv_circ);
    }
}

// ── Graveyard (§10.4) ────────────────────────────────────────────────────

ScheduledBurn plan_graveyard(const SatelliteState& sat) {
    double a = sat.state.r.norm();
    double n = std::sqrt(MU / (a * a * a));

    double dh = GRAVEYARD_RAISE_KM;
    double dv_T = n * dh / 2.0;
    dv_T = std::min(dv_T, MAX_DV);

    RTNMatrix rtn = rtn_frame(sat.state);
    Vec3 dv_eci   = rtn.T * dv_T;

    double burn_time = sat.state.t + std::max(SIGNAL_LATENCY_S,
        (sat.last_burn_t > 0) ? (sat.last_burn_t + COOLDOWN - sat.state.t) : SIGNAL_LATENCY_S);

    return {"GRAVEYARD", burn_time, dv_eci, false};
}

// ── Burn validation ──────────────────────────────────────────────────────

ValidationResult validate_burn(const SatelliteState& sat,
                                 const ScheduledBurn& burn,
                                 double current_time) {
    ValidationResult r;

    if (burn.burn_time < current_time + SIGNAL_LATENCY_S) {
        r.reason = "Burn scheduled before signal latency";
        return r;
    }

    r.cooldown = (sat.last_burn_t < 0 ||
                  burn.burn_time - sat.last_burn_t >= COOLDOWN);
    if (!r.cooldown) {
        r.reason = "Thruster cooldown not elapsed";
        return r;
    }

    if (burn.delta_v.norm() > MAX_DV * 1.01) { // 1% tolerance
        r.reason = "ΔV exceeds 15 m/s limit";
        return r;
    }

    State6 state_at_burn = propagate(sat.state, burn.burn_time - sat.state.t);
    r.los = any_station_los(state_at_burn.r, burn.burn_time);
    if (!r.los) {
        r.reason = "No ground station LOS at burn time";
        return r;
    }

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
