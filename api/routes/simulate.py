import asyncio
import logging
from datetime import datetime, timezone
from fastapi import APIRouter, Request
from models.schemas import SimStepRequest, SimStepResponse

router = APIRouter()
logger = logging.getLogger("odin.simulate")


@router.post("/api/simulate/step", response_model=SimStepResponse)
async def simulate_step(req: SimStepRequest, request: Request):
    loop = asyncio.get_event_loop()
    result = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.simulate_step,
        req.step_seconds,
    )
    ts = datetime.fromtimestamp(result.new_timestamp, tz=timezone.utc)
    logger.info(
        "SIM_STEP  dt=%.1fs  new_ts=%s  collisions=%d  maneuvers_executed=%d",
        req.step_seconds, ts.isoformat(),
        result.collisions_detected, result.maneuvers_executed,
    )
    if result.collisions_detected:
        logger.warning(
            "COLLISION_DETECTED  count=%d  at_ts=%s",
            result.collisions_detected, ts.isoformat(),
        )
    return SimStepResponse(
        new_timestamp=ts,
        collisions_detected=result.collisions_detected,
        maneuvers_executed=result.maneuvers_executed,
    )
