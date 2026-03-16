import asyncio
from datetime import datetime, timezone
from fastapi import APIRouter, Request
from models.schemas import SimStepRequest, SimStepResponse

router = APIRouter()


@router.post("/api/simulate/step", response_model=SimStepResponse)
async def simulate_step(req: SimStepRequest, request: Request):
    loop = asyncio.get_event_loop()
    result = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.simulate_step,
        req.step_seconds,
    )
    return SimStepResponse(
        new_timestamp=datetime.fromtimestamp(result.new_timestamp, tz=timezone.utc),
        collisions_detected=result.collisions_detected,
        maneuvers_executed=result.maneuvers_executed,
    )
