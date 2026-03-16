#pragma once
#include "types.hpp"
#include <vector>
#include <string>

namespace odin {

struct GroundStation {
    std::string id, name;
    double lat_rad, lon_rad, elev_km;
    double min_elev_rad;
};

// Ground stations loaded from ground_stations.csv
// (hardcoded here for reliability)
const std::vector<GroundStation>& get_ground_stations();

// Check if sat_r (ECI, km) is visible from station at epoch_unix
bool has_los(const Vec3& sat_r, const GroundStation& gs, double epoch_unix);

// Returns true if satellite has LOS to ANY station
bool any_station_los(const Vec3& sat_r, double epoch_unix);

// Returns earliest time in [t_start, t_start + window_s] when sat has LOS,
// given that we propagate sat_state forward. Returns -1 if never visible.
double find_next_los_window(const State6& sat_state, double window_s,
                             double time_step_s = 30.0);

} // namespace odin
