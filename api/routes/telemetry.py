import asyncio
import logging
from fastapi import APIRouter, Request
from models.schemas import TelemetryBatch, TelemetryResponse
from engine_bridge import batch_to_cpp

router = APIRouter()
logger = logging.getLogger("odin.telemetry")


@router.post("/api/telemetry", response_model=TelemetryResponse)
async def ingest_telemetry(batch: TelemetryBatch, request: Request):
    loop = asyncio.get_event_loop()
    cpp_batch = batch_to_cpp(batch)
    result = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.ingest_telemetry,
        cpp_batch,
    )
    n_sats = sum(1 for o in batch.objects if o.type == "SATELLITE")
    n_deb  = sum(1 for o in batch.objects if o.type == "DEBRIS")
    logger.info(
        "TELEMETRY_INGESTED  ts=%s  satellites=%d  debris=%d  cdm_warnings=%d",
        batch.timestamp.isoformat(), n_sats, n_deb, result.active_cdm_warnings,
    )
    return TelemetryResponse(
        processed_count=result.processed_count,
        active_cdm_warnings=result.active_cdm_warnings,
    )
