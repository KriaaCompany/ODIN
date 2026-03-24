#pragma once
#include "types.hpp"
#include <vector>
#include <string>

namespace odin {

// ── B-plane result ─────────────────────────────────────────────────────
struct BPlane {
    Vec3   xi_hat, eta_hat, t_hat;  // B-plane basis vectors
    double b_xi, b_eta;             // miss vector in B-plane
    double miss_dist;               // |b| km
};

BPlane compute_bplane(const Vec3& dr, const Vec3& dv);

// ── Gonzalo STM evasion plan ──────────────────────────────────────────
struct EvasionPlan {
    ScheduledBurn evasion;
    ScheduledBurn recovery;
    ScheduledBurn recovery2;          // second recovery circularization burn
    bool   has_recovery2 = false;     // true if phasing orbit recovery
    bool   feasible      = false;
    double dv_total_kms  = 0.0;       // total ΔV budget (evasion + recovery)
    std::string reason;
};

// Gonzalo STM method (§6): B-plane sensitivity via finite-difference STM,
// minimum-norm pseudoinverse ΔV. Selects optimal burn epoch (k*T_orbit
// before TCA). Target miss distance = 150m (50m margin).
EvasionPlan plan_evasion_gonzalo(const SatelliteState& sat,
                                  const ConjunctionWarning& cdm,
                                  const DebrisState& deb);

// Fallback CW tangential burn (kept for edge cases where STM is singular)
EvasionPlan plan_evasion_cw(const SatelliteState& sat,
                             const ConjunctionWarning& cdm);

// ── Recovery ──────────────────────────────────────────────────────────
// Phasing orbit recovery (§8): 2-burn return to nominal slot in N orbits.
// burn1 = phasing burn, burn2 = circularization after N orbits.
void plan_recovery_phasing(EvasionPlan& plan,
                            const SatelliteState& sat,
                            double t_after_tca,
                            double evasion_dv_t);  // tangential dV applied

// ── Graveyard / Validation ────────────────────────────────────────────
ScheduledBurn plan_graveyard(const SatelliteState& sat);

struct ValidationResult {
    bool valid    = false;
    bool los      = false;
    bool fuel     = false;
    bool cooldown = false;
    double mass_after_kg = 0;
    std::string reason;
};

ValidationResult validate_burn(const SatelliteState& sat,
                                 const ScheduledBurn& burn,
                                 double current_time);

} // namespace odin
