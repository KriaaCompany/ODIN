#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/operators.h>
#include "sim_state.hpp"

namespace py = pybind11;
using namespace odin;

PYBIND11_MODULE(odin_engine, m) {
    m.doc() = "ODIN C++ physics engine";

    // ── Input types ──────────────────────────────────────────────────────────

    py::class_<TelemetryObject>(m, "TelemetryObject")
        .def(py::init<>())
        .def_readwrite("id",   &TelemetryObject::id)
        .def_readwrite("type", &TelemetryObject::type)
        .def_readwrite("rx",   &TelemetryObject::rx)
        .def_readwrite("ry",   &TelemetryObject::ry)
        .def_readwrite("rz",   &TelemetryObject::rz)
        .def_readwrite("vx",   &TelemetryObject::vx)
        .def_readwrite("vy",   &TelemetryObject::vy)
        .def_readwrite("vz",   &TelemetryObject::vz);

    py::class_<TelemetryBatchCpp>(m, "TelemetryBatchCpp")
        .def(py::init<>())
        .def_readwrite("timestamp", &TelemetryBatchCpp::timestamp)
        .def_readwrite("objects",   &TelemetryBatchCpp::objects);

    py::class_<BurnCommand>(m, "BurnCommand")
        .def(py::init<>())
        .def_readwrite("burn_id",   &BurnCommand::burn_id)
        .def_readwrite("burn_time", &BurnCommand::burn_time)
        .def_readwrite("dvx",       &BurnCommand::dvx)
        .def_readwrite("dvy",       &BurnCommand::dvy)
        .def_readwrite("dvz",       &BurnCommand::dvz);

    py::class_<ManeuverRequest>(m, "ManeuverRequest")
        .def(py::init<>())
        .def_readwrite("satellite_id", &ManeuverRequest::satellite_id)
        .def_readwrite("burns",        &ManeuverRequest::burns);

    // ── Result types ─────────────────────────────────────────────────────────

    py::class_<TelemetryResult>(m, "TelemetryResult")
        .def_readonly("processed_count",     &TelemetryResult::processed_count)
        .def_readonly("active_cdm_warnings", &TelemetryResult::active_cdm_warnings);

    py::class_<ManeuverResult>(m, "ManeuverResult")
        .def_readonly("accepted",                    &ManeuverResult::accepted)
        .def_readonly("ground_station_los",          &ManeuverResult::ground_station_los)
        .def_readonly("sufficient_fuel",             &ManeuverResult::sufficient_fuel)
        .def_readonly("projected_mass_remaining_kg", &ManeuverResult::projected_mass_remaining_kg)
        .def_readonly("rejection_reason",            &ManeuverResult::rejection_reason);

    py::class_<StepResult>(m, "StepResult")
        .def_readonly("new_timestamp",       &StepResult::new_timestamp)
        .def_readonly("collisions_detected", &StepResult::collisions_detected)
        .def_readonly("maneuvers_executed",  &StepResult::maneuvers_executed);

    py::class_<SatSnapshot>(m, "SatSnapshot")
        .def_readonly("id",      &SatSnapshot::id)
        .def_readonly("status",  &SatSnapshot::status)
        .def_readonly("lat",     &SatSnapshot::lat)
        .def_readonly("lon",     &SatSnapshot::lon)
        .def_readonly("fuel_kg", &SatSnapshot::fuel_kg)
        .def_readonly("alt_km",  &SatSnapshot::alt_km)
        .def_readonly("rx",         &SatSnapshot::rx)
        .def_readonly("ry",         &SatSnapshot::ry)
        .def_readonly("rz",         &SatSnapshot::rz)
        .def_readonly("vx",         &SatSnapshot::vx)
        .def_readonly("vy",         &SatSnapshot::vy)
        .def_readonly("vz",         &SatSnapshot::vz)
        .def_readonly("uptime_pct", &SatSnapshot::uptime_pct);

    py::class_<DebrisSnap>(m, "DebrisSnap")
        .def_readonly("id",     &DebrisSnap::id)
        .def_readonly("lat",    &DebrisSnap::lat)
        .def_readonly("lon",    &DebrisSnap::lon)
        .def_readonly("alt_km", &DebrisSnap::alt_km);

    py::class_<SnapshotData>(m, "SnapshotData")
        .def_readonly("timestamp",  &SnapshotData::timestamp)
        .def_readonly("satellites", &SnapshotData::satellites)
        .def_readonly("debris",     &SnapshotData::debris);

    py::class_<CDMEntry>(m, "CDMEntry")
        .def_readonly("sat_id",       &CDMEntry::sat_id)
        .def_readonly("deb_id",       &CDMEntry::deb_id)
        .def_readonly("tca_unix",     &CDMEntry::tca_unix)
        .def_readonly("tca_minutes",  &CDMEntry::tca_minutes)
        .def_readonly("miss_dist_km", &CDMEntry::miss_dist_km)
        .def_readonly("rel_x",        &CDMEntry::rel_x)
        .def_readonly("rel_y",        &CDMEntry::rel_y)
        .def_readonly("rel_z",        &CDMEntry::rel_z)
        .def_readonly("critical",     &CDMEntry::critical);

    py::class_<BurnEntry>(m, "BurnEntry")
        .def_readonly("sat_id",         &BurnEntry::sat_id)
        .def_readonly("burn_id",        &BurnEntry::burn_id)
        .def_readonly("burn_time_unix", &BurnEntry::burn_time_unix)
        .def_readonly("executed",       &BurnEntry::executed);

    // ── Main simulation state ─────────────────────────────────────────────────

    py::class_<SimulationState>(m, "SimulationState")
        .def(py::init<>())
        .def("ingest_telemetry",  &SimulationState::ingest_telemetry,
             py::call_guard<py::gil_scoped_release>())
        .def("simulate_step",     &SimulationState::simulate_step,
             py::call_guard<py::gil_scoped_release>())
        .def("schedule_maneuver", &SimulationState::schedule_maneuver,
             py::call_guard<py::gil_scoped_release>())
        .def("get_snapshot",      &SimulationState::get_snapshot,
             py::call_guard<py::gil_scoped_release>())
        .def("get_active_cdms",   &SimulationState::get_active_cdms,
             py::call_guard<py::gil_scoped_release>())
        .def("get_scheduled_burns", &SimulationState::get_scheduled_burns,
             py::call_guard<py::gil_scoped_release>());
}
