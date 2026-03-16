#pragma once
#include "types.hpp"
#include "kdtree.hpp"
#include <unordered_map>
#include <vector>

namespace odin {

// SO-filter: precompute Cook's circle parameters for an object
// Call once when object is first ingested or elements change significantly
SOParams compute_so_params(const MeanElements& me);

// Convert osculating state vector to mean elements (simplified Kozai-Lyddane)
MeanElements state_to_mean_elements(const State6& s);

// Update short-term radial bounds for a conjunction window of duration_s
// Must be called at start of each 24h lookahead before filtering
void update_so_bounds(SOParams& so, double duration_s);

// Stage 1: SO-filter pair test
// Returns true if the pair is ELIMINATED (cannot collide)
bool so_filter_eliminate(const SOParams& a, const SOParams& b);

// Stage 2: MOID approximation (simplified)
// Returns minimum orbital intersection distance (km) between two states
double approximate_moid(const State6& s1, const State6& s2);

// Stage 3: Time filter — find Time of Closest Approach
// Returns TCA (relative seconds from s1.t) and minimum distance
// search_interval_s: resolution of initial coarse search (default 30s)
struct TCAResult {
    double tca_offset_s;   // seconds from current time
    double miss_dist_km;
    Vec3   rel_pos;        // at TCA
};
TCAResult find_tca(State6 s1, State6 s2, double window_s, double coarse_dt = 30.0);

class ConjunctionPipeline {
public:
    // Run full 3-stage pipeline for all sat-debris pairs
    // window_s: lookahead window (86400 = 24h)
    std::vector<ConjunctionWarning> run(
        const std::unordered_map<std::string, SatelliteState>& sats,
        const std::unordered_map<std::string, DebrisState>& debris,
        double window_s = 86400.0
    );

private:
    KDTree kdtree_;
    // Cache debris positions for k-d tree
    std::vector<std::string>  deb_ids_;
    std::vector<Vec3>         deb_positions_;
};

} // namespace odin
