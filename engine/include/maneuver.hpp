#pragma once
#include "types.hpp"
#include <vector>
#include <string>

namespace odin {

// Compute evasion burn (in ECI, km/s) to push satellite to safe distance
// given a conjunction warning. May return zero-vector if no burn needed.
// Uses prograde/retrograde maneuver preferentially.
struct EvasionPlan {
    ScheduledBurn evasion;
    ScheduledBurn recovery;
    bool feasible = false;
    std::string reason;
};

EvasionPlan plan_evasion(const SatelliteState& sat,
                          const ConjunctionWarning& cdm);

// Graveyard orbit burn: raise apogee ~25 km above current
ScheduledBurn plan_graveyard(const SatelliteState& sat);

// Validate burn request against all constraints
struct ValidationResult {
    bool valid = false;
    bool los   = false;
    bool fuel  = false;
    bool cooldown = false;
    double mass_after_kg = 0;
    std::string reason;
};

ValidationResult validate_burn(const SatelliteState& sat,
                                 const ScheduledBurn& burn,
                                 double current_time);

} // namespace odin
