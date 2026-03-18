from __future__ import annotations
from datetime import datetime
from typing import Literal
from pydantic import BaseModel, Field


# ── Telemetry ──────────────────────────────────────────────────────────────

class Vec3(BaseModel):
    x: float
    y: float
    z: float


class TelemetryObject(BaseModel):
    id: str
    type: Literal["SATELLITE", "DEBRIS"]
    r: Vec3
    v: Vec3


class TelemetryBatch(BaseModel):
    timestamp: datetime
    objects: list[TelemetryObject]


class TelemetryResponse(BaseModel):
    status: str = "ACK"
    processed_count: int
    active_cdm_warnings: int


# ── Maneuver ───────────────────────────────────────────────────────────────

class BurnCommand(BaseModel):
    burn_id: str
    burnTime: datetime
    deltaV_vector: Vec3


class ManeuverScheduleRequest(BaseModel):
    satelliteId: str
    maneuver_sequence: list[BurnCommand]


class ManeuverValidation(BaseModel):
    ground_station_los: bool
    sufficient_fuel: bool
    projected_mass_remaining_kg: float


class ManeuverScheduleResponse(BaseModel):
    status: str
    validation: ManeuverValidation


# ── Simulate Step ─────────────────────────────────────────────────────────

class SimStepRequest(BaseModel):
    step_seconds: float = Field(gt=0)


class SimStepResponse(BaseModel):
    status: str = "STEP_COMPLETE"
    new_timestamp: datetime
    collisions_detected: int
    maneuvers_executed: int


# ── Visualization Snapshot ────────────────────────────────────────────────

class SatelliteSnapshot(BaseModel):
    id: str
    lat: float
    lon: float
    fuel_kg: float
    status: str
    uptime_pct: float = 100.0  # % time within 10 km nominal slot


class SnapshotResponse(BaseModel):
    timestamp: datetime
    satellites: list[SatelliteSnapshot]
    debris_cloud: list[list]  # [id, lat, lon, alt_km] tuples
