import asyncio
from fastapi import APIRouter, Request, HTTPException
from models.schemas import ManeuverScheduleRequest, ManeuverScheduleResponse, ManeuverValidation
from engine_bridge import maneuver_to_cpp

router = APIRouter()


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
        raise HTTPException(status_code=400, detail=result.rejection_reason)

    return ManeuverScheduleResponse(
        status="SCHEDULED",
        validation=ManeuverValidation(
            ground_station_los=result.ground_station_los,
            sufficient_fuel=result.sufficient_fuel,
            projected_mass_remaining_kg=result.projected_mass_remaining_kg,
        ),
    )
