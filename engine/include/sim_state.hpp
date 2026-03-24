#pragma once
#include "types.hpp"
#include "conjunction.hpp"
#include <unordered_map>
#include <shared_mutex>
#include <atomic>
#include <string>

namespace odin {

class SimulationState {
public:
    SimulationState();

    // Called by POST /api/telemetry
    TelemetryResult ingest_telemetry(const TelemetryBatchCpp& batch);

    // Called by POST /api/simulate/step  (releases Python GIL via pybind11)
    StepResult simulate_step(double dt_seconds);

    // Called by POST /api/maneuver/schedule
    ManeuverResult schedule_maneuver(const ManeuverRequest& req);

    // Called by GET /api/visualization/snapshot
    SnapshotData get_snapshot() const;

    // Called by GET /api/visualization/cdms
    std::vector<CDMEntry>  get_active_cdms()      const;

    // Called by GET /api/visualization/burns
    std::vector<BurnEntry> get_scheduled_burns()  const;

private:
    mutable std::shared_mutex rw_mutex_;

    std::unordered_map<std::string, SatelliteState> satellites_;
    std::unordered_map<std::string, DebrisState>    debris_;
    std::vector<ConjunctionWarning>                  active_cdms_;

    std::atomic<double>  sim_time_{0.0};
    std::atomic<int>     total_collisions_{0};
    std::atomic<int>     total_maneuvers_{0};

    ConjunctionPipeline conjunction_pipeline_;

    void execute_pending_burns(double t_start, double t_end);
    void check_collisions();
    void run_conjunction_scan();
    void check_eol_satellites();
    void auto_schedule_evasions();
};

} // namespace odin
