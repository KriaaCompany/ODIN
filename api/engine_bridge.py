"""
Helpers to convert between Pydantic schemas and C++ types.
"""
from __future__ import annotations
from datetime import datetime, timezone
from typing import TYPE_CHECKING

import odin_engine

if TYPE_CHECKING:
    from models.schemas import TelemetryBatch, ManeuverScheduleRequest


def unix_ts(dt: datetime) -> float:
    """Convert timezone-aware datetime to Unix timestamp (float seconds)."""
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=timezone.utc)
    return dt.timestamp()


def batch_to_cpp(batch) -> odin_engine.TelemetryBatchCpp:
    cpp = odin_engine.TelemetryBatchCpp()
    cpp.timestamp = unix_ts(batch.timestamp)
    objs = []
    for o in batch.objects:
        obj = odin_engine.TelemetryObject()
        obj.id   = o.id
        obj.type = o.type
        obj.rx   = o.r.x
        obj.ry   = o.r.y
        obj.rz   = o.r.z
        obj.vx   = o.v.x
        obj.vy   = o.v.y
        obj.vz   = o.v.z
        objs.append(obj)
    cpp.objects = objs
    return cpp


def maneuver_to_cpp(req) -> odin_engine.ManeuverRequest:
    cpp = odin_engine.ManeuverRequest()
    cpp.satellite_id = req.satelliteId
    burns = []
    for b in req.maneuver_sequence:
        bc = odin_engine.BurnCommand()
        bc.burn_id   = b.burn_id
        bc.burn_time = unix_ts(b.burnTime)
        bc.dvx       = b.deltaV_vector.x
        bc.dvy       = b.deltaV_vector.y
        bc.dvz       = b.deltaV_vector.z
        burns.append(bc)
    cpp.burns = burns
    return cpp
