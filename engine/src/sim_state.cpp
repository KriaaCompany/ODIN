#include "sim_state.hpp"
#include "propagator.hpp"
#include "maneuver.hpp"
#include "groundstation.hpp"
#include "kdtree.hpp"
#include <algorithm>
#include <mutex>
#include <shared_mutex>

#ifdef ODIN_USE_OPENMP
#include <omp.h>
#endif

namespace odin {

SimulationState::SimulationState() {}

TelemetryResult SimulationState::ingest_telemetry(const TelemetryBatchCpp& batch) {
    std::unique_lock<std::shared_mutex> lock(rw_mutex_);

    // Advance sim_time to batch timestamp if it is ahead
    double current = sim_time_.load();
    if (batch.timestamp > current) sim_time_.store(batch.timestamp);

    // Epoch at which all states must be stored — the simulation clock
    double target_t = std::max(batch.timestamp, current);

    for (const auto& obj : batch.objects) {
        State6 s;
        s.r = {obj.rx, obj.ry, obj.rz};
        s.v = {obj.vx, obj.vy, obj.vz};
        s.t = batch.timestamp;

        // ── Temporal reconciliation ──────────────────────────────────────
        // If the batch epoch is behind sim_time, propagate state forward
        // so all stored objects share the same epoch as the simulation
        // clock. Without this, conjunction detection evaluates states at
        // inconsistent times, producing non-physical results (negative
        // TCA, missed conjunctions, phantom warnings).
        double dt = target_t - s.t;
        if (dt > INTEGRATION_EPS) {
            s = propagate(s, dt);
            // s.t is now target_t after propagation
        }

        if (obj.type == "SATELLITE") {
            auto it = satellites_.find(obj.id);
            if (it != satellites_.end()) {
                it->second.state = s;
                // Recompute SO params on state update
                MeanElements me = state_to_mean_elements(s);
                it->second.so = compute_so_params(me);
            } else {
                SatelliteState sat;
                sat.id          = obj.id;
                sat.state       = s;
                sat.nominal_slot = s;  // initial slot = current position
                MeanElements me = state_to_mean_elements(s);
                sat.so = compute_so_params(me);
                satellites_[obj.id] = sat;
            }
        } else {  // DEBRIS
            auto it = debris_.find(obj.id);
            if (it != debris_.end()) {
                it->second.state = s;
                MeanElements me = state_to_mean_elements(s);
                it->second.so = compute_so_params(me);
            } else {
                DebrisState deb;
                deb.id    = obj.id;
                deb.state = s;
                MeanElements me = state_to_mean_elements(s);
                deb.so = compute_so_params(me);
                debris_[obj.id] = deb;
            }
        }
    }

    return { (int)batch.objects.size(), (int)active_cdms_.size() };
}

StepResult SimulationState::simulate_step(double dt_seconds) {
    int maneuvers_this_step = 0;
    int collisions_this_step = 0;

    std::unique_lock<std::shared_mutex> lock(rw_mutex_);

    double t_start = sim_time_.load();
    double t_end   = t_start + dt_seconds;

    // Sub-step loop at RK4_DT resolution
    double sub_dt = RK4_DT;
    for (double t = t_start; t < t_end; t += sub_dt) {
        double actual_dt = std::min(sub_dt, t_end - t);

        // Propagate satellites (OpenMP parallel if available)
        {
            std::vector<SatelliteState*> sat_ptrs;
            sat_ptrs.reserve(satellites_.size());
            for (auto& [id, sat] : satellites_) {
                if (!(sat.eol_flagged && sat.pending_burns.empty()))
                    sat_ptrs.push_back(&sat);
            }
#ifdef ODIN_USE_OPENMP
            #pragma omp parallel for schedule(dynamic)
#endif
            for (int i = 0; i < (int)sat_ptrs.size(); ++i)
                sat_ptrs[i]->state = propagate(sat_ptrs[i]->state, actual_dt);
        }

        // Propagate debris (OpenMP parallel if available)
        {
            std::vector<DebrisState*> deb_ptrs;
            deb_ptrs.reserve(debris_.size());
            for (auto& [id, deb] : debris_) deb_ptrs.push_back(&deb);
#ifdef ODIN_USE_OPENMP
            #pragma omp parallel for schedule(dynamic)
#endif
            for (int i = 0; i < (int)deb_ptrs.size(); ++i)
                deb_ptrs[i]->state = propagate(deb_ptrs[i]->state, actual_dt);
        }

        // Execute burns in window [t, t + actual_dt]
        double win_end = t + actual_dt;
        for (auto& [id, sat] : satellites_) {
            for (auto& burn : sat.pending_burns) {
                if (!burn.executed && burn.burn_time >= t && burn.burn_time < win_end) {
                    if (burn.delta_v.norm() < MIN_BURN_DV) {
                        burn.executed = true; // skip negligible burns
                        continue;
                    }
                    // Verify LOS at burn time
                    if (any_station_los(sat.state.r, burn.burn_time)) {
                        double dv_mag = burn.delta_v.norm();
                        apply_burn(sat, burn.delta_v);
                        burn.executed = true;
                        ++maneuvers_this_step;
                        ++total_maneuvers_;
                        // §10.3 fuel accounting
                        sat.total_dv_consumed += dv_mag;
                        sat.burn_count++;
                    }
                }
            }
            // Remove executed burns
            sat.pending_burns.erase(
                std::remove_if(sat.pending_burns.begin(), sat.pending_burns.end(),
                    [](const ScheduledBurn& b){ return b.executed; }),
                sat.pending_burns.end()
            );
        }

        // Collision detection — k-d tree spatial query, O(S × log D)
        if (!debris_.empty() && !satellites_.empty()) {
            std::vector<Vec3> deb_pos;
            deb_pos.reserve(debris_.size());
            for (const auto& [id, deb] : debris_) deb_pos.push_back(deb.state.r);
            KDTree coll_tree;
            coll_tree.build(deb_pos);
            for (const auto& [sat_id, sat] : satellites_) {
                auto hits = coll_tree.radius_search(sat.state.r, COLLISION_DIST);
                int n = (int)hits.size();
                collisions_this_step += n;
                total_collisions_    += n;
            }
        }
    }

    sim_time_.store(t_end);

    // Check station-keeping (update status + accumulate uptime)
    for (auto& [id, sat] : satellites_) {
        // Propagate nominal slot to current time
        sat.nominal_slot = propagate(sat.nominal_slot, dt_seconds);
        double drift     = (sat.state.r - sat.nominal_slot.r).norm();
        sat.in_maneuver  = (drift > SLOT_RADIUS);
        // Uptime tracking
        sat.uptime_total_s += dt_seconds;
        if (!sat.in_maneuver) sat.uptime_in_slot_s += dt_seconds;

        // EOL check
        if (!sat.eol_flagged && sat.fuel_kg / INIT_FUEL <= EOL_FUEL_FRAC) {
            sat.eol_flagged = true;
            ScheduledBurn gy = plan_graveyard(sat);
            sat.pending_burns.push_back(gy);
        }
    }

    // Re-run conjunction scan for next 24h
    run_conjunction_scan();

    // Auto-schedule evasions for critical conjunctions
    auto_schedule_evasions();

    return { t_end, collisions_this_step, maneuvers_this_step };
}

ManeuverResult SimulationState::schedule_maneuver(const ManeuverRequest& req) {
    std::unique_lock<std::shared_mutex> lock(rw_mutex_);

    auto it = satellites_.find(req.satellite_id);
    if (it == satellites_.end()) {
        ManeuverResult r;
        r.rejection_reason = "Satellite ID not found";
        return r;
    }
    SatelliteState& sat = it->second;

    // Validate all burns in sequence
    ManeuverResult result;
    double last_burn_t    = sat.last_burn_t;
    double fuel_remaining = sat.fuel_kg;

    for (const auto& bc : req.burns) {
        ScheduledBurn burn { bc.burn_id, bc.burn_time,
                              {bc.dvx, bc.dvy, bc.dvz}, false };

        // Temp: check against current state + previously scheduled burns
        SatelliteState temp_sat = sat;
        temp_sat.last_burn_t = last_burn_t;
        temp_sat.fuel_kg     = fuel_remaining;

        ValidationResult vr = validate_burn(temp_sat, burn, sim_time_.load());
        if (!vr.valid) {
            result.rejection_reason   = vr.reason;
            result.ground_station_los = vr.los;
            result.sufficient_fuel    = vr.fuel;
            result.accepted           = false;
            return result;
        }
        last_burn_t = bc.burn_time;
        double m_wet = DRY_MASS + fuel_remaining;
        fuel_remaining -= fuel_consumed(burn.delta_v.norm(), m_wet);
    }

    // All burns validated: add to satellite's queue
    for (const auto& bc : req.burns) {
        sat.pending_burns.push_back({ bc.burn_id, bc.burn_time,
                                       {bc.dvx, bc.dvy, bc.dvz}, false });
    }

    result.accepted                      = true;
    result.ground_station_los            = true;
    result.sufficient_fuel               = true;
    result.projected_mass_remaining_kg   = DRY_MASS + fuel_remaining;
    return result;
}

SnapshotData SimulationState::get_snapshot() const {
    std::shared_lock<std::shared_mutex> lock(rw_mutex_);

    SnapshotData snap;
    snap.timestamp = sim_time_.load();

    // Build per-satellite CDM severity for UI status:
    //   CRITICAL (2): miss_dist < 1 km — evasion burn scheduled
    //   WARNING  (1): miss_dist < CDM_REPORT_THRESHOLD_KM (5 km)
    constexpr double UI_CRITICAL_KM = 1.0;
    double now = sim_time_.load();
    std::unordered_map<std::string, int> cdm_severity;
    for (const auto& cdm : active_cdms_) {
        if (cdm.tca < now - 300.0) continue;  // skip stale (TCA > 5 min ago)
        int sev = (cdm.miss_dist < UI_CRITICAL_KM) ? 2
                : (cdm.miss_dist < CDM_REPORT_THRESHOLD_KM) ? 1 : 0;
        auto it = cdm_severity.find(cdm.sat_id);
        if (it == cdm_severity.end() || sev > it->second)
            cdm_severity[cdm.sat_id] = sev;
    }

    for (const auto& [id, sat] : satellites_) {
        SatSnapshot ss;
        ss.id      = id;
        ss.fuel_kg = sat.fuel_kg;
        eci_to_geo(sat.state.r, sat.state.t, ss.lat, ss.lon, ss.alt_km);
        int sev = 0;
        auto sit = cdm_severity.find(id);
        if (sit != cdm_severity.end()) sev = sit->second;
        bool low_fuel = (sat.fuel_kg / INIT_FUEL) < 0.20;
        if (sat.eol_flagged)           ss.status = "EOL";
        else if (sev == 2)             ss.status = "CRITICAL";
        else if (sev == 1 || low_fuel) ss.status = "WARNING";
        else if (sat.in_maneuver)      ss.status = "MANEUVERING";
        else                           ss.status = "NOMINAL";
        ss.rx = sat.state.r.x;
        ss.ry = sat.state.r.y;
        ss.rz = sat.state.r.z;
        ss.vx = sat.state.v.x;
        ss.vy = sat.state.v.y;
        ss.vz = sat.state.v.z;
        ss.uptime_pct = (sat.uptime_total_s > 0.0)
            ? 100.0 * sat.uptime_in_slot_s / sat.uptime_total_s
            : 100.0;
        snap.satellites.push_back(ss);
    }

    for (const auto& [id, deb] : debris_) {
        DebrisSnap ds;
        ds.id = id;
        eci_to_geo(deb.state.r, deb.state.t, ds.lat, ds.lon, ds.alt_km);
        snap.debris.push_back(ds);
    }

    return snap;
}

void SimulationState::run_conjunction_scan() {
    auto warnings    = conjunction_pipeline_.run(satellites_, debris_, CONJUNCTION_LOOKAHEAD_S);
    active_cdms_     = std::move(warnings);
}

void SimulationState::auto_schedule_evasions() {
    // §11: Tiered CAM dispatch
    for (auto& cdm : active_cdms_) {
        if (!cdm.critical || cdm.maneuver_scheduled) continue;

        auto it = satellites_.find(cdm.sat_id);
        if (it == satellites_.end()) continue;
        SatelliteState& sat = it->second;
        if (sat.eol_flagged) continue;

        // Try Gonzalo STM method first (§6 — fuel-optimal)
        auto deb_it = debris_.find(cdm.deb_id);
        EvasionPlan plan;
        if (deb_it != debris_.end()) {
            plan = plan_evasion_gonzalo(sat, cdm, deb_it->second);
        }
        // Fallback to CW if STM fails (degenerate geometry / no debris state)
        if (!plan.feasible) {
            plan = plan_evasion_cw(sat, cdm);
        }

        if (plan.feasible) {
            sat.pending_burns.push_back(plan.evasion);
            sat.pending_burns.push_back(plan.recovery);
            if (plan.has_recovery2)
                sat.pending_burns.push_back(plan.recovery2);
            cdm.maneuver_scheduled = true;
        }
    }
}

// Stub implementations for private helpers declared in the header
// (logic is inlined into simulate_step and run_conjunction_scan above)
void SimulationState::execute_pending_burns(double /*t_start*/, double /*t_end*/) {}
void SimulationState::check_collisions() {}
void SimulationState::check_eol_satellites() {}

std::vector<CDMEntry> SimulationState::get_active_cdms() const {
    std::shared_lock<std::shared_mutex> lock(rw_mutex_);
    double now = sim_time_.load();
    std::vector<CDMEntry> out;
    for (const auto& cdm : active_cdms_) {
        double minutes = (cdm.tca - now) / 60.0;
        if (minutes < -5.0) continue;  // skip stale CDMs (TCA > 5 min ago)
        CDMEntry e;
        e.sat_id      = cdm.sat_id;
        e.deb_id      = cdm.deb_id;
        e.tca_unix    = cdm.tca;
        e.tca_minutes = minutes;
        e.miss_dist_km= cdm.miss_dist;
        e.rel_x       = cdm.rel_pos.x;
        e.rel_y       = cdm.rel_pos.y;
        e.rel_z       = cdm.rel_pos.z;
        e.critical    = cdm.critical;
        out.push_back(e);
    }
    return out;
}

std::vector<BurnEntry> SimulationState::get_scheduled_burns() const {
    std::shared_lock<std::shared_mutex> lock(rw_mutex_);
    std::vector<BurnEntry> out;
    for (const auto& [id, sat] : satellites_) {
        for (const auto& burn : sat.pending_burns) {
            BurnEntry e;
            e.sat_id        = id;
            e.burn_id       = burn.burn_id;
            e.burn_time_unix= burn.burn_time;
            e.executed      = burn.executed;
            out.push_back(e);
        }
    }
    return out;
}

} // namespace odin
