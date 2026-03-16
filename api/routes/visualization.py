import asyncio
from datetime import datetime, timezone
from fastapi import APIRouter, Request
from models.schemas import SnapshotResponse, SatelliteSnapshot

router = APIRouter()


@router.get("/api/visualization/snapshot", response_model=SnapshotResponse)
async def get_snapshot(request: Request):
    loop = asyncio.get_event_loop()
    snap = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.get_snapshot,
    )
    satellites = [
        SatelliteSnapshot(
            id=s.id,
            lat=s.lat,
            lon=s.lon,
            fuel_kg=s.fuel_kg,
            status=s.status,
        )
        for s in snap.satellites
    ]
    # Compressed debris format: [id, lat, lon, alt_km]
    debris_cloud = [
        [d.id, round(d.lat, 4), round(d.lon, 4), round(d.alt_km, 2)]
        for d in snap.debris
    ]
    return SnapshotResponse(
        timestamp=datetime.fromtimestamp(snap.timestamp, tz=timezone.utc),
        satellites=satellites,
        debris_cloud=debris_cloud,
    )
