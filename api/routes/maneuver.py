import asyncio
import logging
from fastapi import APIRouter, Request, HTTPException
from models.schemas import ManeuverScheduleRequest, ManeuverScheduleResponse, ManeuverValidation
from engine_bridge import maneuver_to_cpp

router = APIRouter()
logger = logging.getLogger("odin.maneuver")


@router.post("/api/maneuver/schedule", response_model=ManeuverScheduleResponse,
             status_code=202)
async def schedule_maneuver(req: ManeuverScheduleRequest, request: Request):
    loop = asyncio.get_event_loop()
    cpp_req = maneuver_to_cpp(req)
    result = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.schedule_maneuver,
        cpp_req,
    )
    if not result.accepted:
        logger.warning(
            "MANEUVER_REJECTED  sat=%s  burns=%d  reason=%s",
            req.satelliteId, len(req.maneuver_sequence), result.rejection_reason,
        )
        raise HTTPException(status_code=400, detail=result.rejection_reason)

    burn_ids = [b.burn_id for b in req.maneuver_sequence]
    burn_times = [b.burnTime.isoformat() for b in req.maneuver_sequence]
    dv_mags = [
        round((b.deltaV_vector.x**2 + b.deltaV_vector.y**2 + b.deltaV_vector.z**2)**0.5 * 1000, 3)
        for b in req.maneuver_sequence
    ]
    logger.info(
        "MANEUVER_SCHEDULED  sat=%s  burns=%s  times=%s  dv_ms=%s  "
        "los=%s  fuel_ok=%s  mass_after_kg=%.2f",
        req.satelliteId, burn_ids, burn_times, dv_mags,
        result.ground_station_los, result.sufficient_fuel,
        result.projected_mass_remaining_kg,
    )
    return ManeuverScheduleResponse(
        status="SCHEDULED",
        validation=ManeuverValidation(
            ground_station_los=result.ground_station_los,
            sufficient_fuel=result.sufficient_fuel,
            projected_mass_remaining_kg=result.projected_mass_remaining_kg,
        ),
    )
