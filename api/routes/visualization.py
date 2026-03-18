import asyncio
import math
import time
from datetime import datetime, timezone
from fastapi import APIRouter, Request
from models.schemas import SnapshotResponse, SatelliteSnapshot

router = APIRouter()

# ── Physics constants ──────────────────────────────────────────────────────
MU  = 398600.4418   # km³/s²
R_E = 6378.137      # km
J2  = 1.08263e-3
GMST_J2000_DEG = 280.46061837
EARTH_ROT_DEG_PER_DAY = 360.98564736629


# ── Pure-Python J2 propagator ──────────────────────────────────────────────

def _accel(rx, ry, rz):
    r2 = rx*rx + ry*ry + rz*rz
    r  = math.sqrt(r2)
    r3 = r2 * r
    r5 = r3 * r2
    c  = 1.5 * J2 * MU * R_E * R_E / r5
    z2r2 = rz * rz / r2
    ax = -MU * rx / r3 + c * rx * (5 * z2r2 - 1)
    ay = -MU * ry / r3 + c * ry * (5 * z2r2 - 1)
    az = -MU * rz / r3 + c * rz * (5 * z2r2 - 3)
    return ax, ay, az


def _rk4_step(rx, ry, rz, vx, vy, vz, dt):
    ax1, ay1, az1 = _accel(rx, ry, rz)
    k1rx, k1ry, k1rz = vx*dt, vy*dt, vz*dt
    k1vx, k1vy, k1vz = ax1*dt, ay1*dt, az1*dt

    ax2, ay2, az2 = _accel(rx+k1rx/2, ry+k1ry/2, rz+k1rz/2)
    k2rx, k2ry, k2rz = (vx+k1vx/2)*dt, (vy+k1vy/2)*dt, (vz+k1vz/2)*dt
    k2vx, k2vy, k2vz = ax2*dt, ay2*dt, az2*dt

    ax3, ay3, az3 = _accel(rx+k2rx/2, ry+k2ry/2, rz+k2rz/2)
    k3rx, k3ry, k3rz = (vx+k2vx/2)*dt, (vy+k2vy/2)*dt, (vz+k2vz/2)*dt
    k3vx, k3vy, k3vz = ax3*dt, ay3*dt, az3*dt

    ax4, ay4, az4 = _accel(rx+k3rx, ry+k3ry, rz+k3rz)
    k4rx, k4ry, k4rz = (vx+k3vx)*dt, (vy+k3vy)*dt, (vz+k3vz)*dt
    k4vx, k4vy, k4vz = ax4*dt, ay4*dt, az4*dt

    rx2 = rx + (k1rx + 2*k2rx + 2*k3rx + k4rx) / 6
    ry2 = ry + (k1ry + 2*k2ry + 2*k3ry + k4ry) / 6
    rz2 = rz + (k1rz + 2*k2rz + 2*k3rz + k4rz) / 6
    vx2 = vx + (k1vx + 2*k2vx + 2*k3vx + k4vx) / 6
    vy2 = vy + (k1vy + 2*k2vy + 2*k3vy + k4vy) / 6
    vz2 = vz + (k1vz + 2*k2vz + 2*k3vz + k4vz) / 6
    return rx2, ry2, rz2, vx2, vy2, vz2


def _eci_to_geo(rx, ry, rz, t_unix):
    JD = t_unix / 86400.0 + 2440587.5
    gmst_deg = (GMST_J2000_DEG + EARTH_ROT_DEG_PER_DAY * (JD - 2451545.0)) % 360.0
    gmst = math.radians(gmst_deg)
    # Rotate ECI → ECEF
    x_e =  rx * math.cos(gmst) + ry * math.sin(gmst)
    y_e = -rx * math.sin(gmst) + ry * math.cos(gmst)
    z_e =  rz
    r_xy = math.sqrt(x_e*x_e + y_e*y_e)
    lat  = math.degrees(math.atan2(z_e, r_xy))
    lon  = math.degrees(math.atan2(y_e, x_e))
    alt  = math.sqrt(rx*rx + ry*ry + rz*rz) - R_E
    return lat, lon, alt


def _predict_track(rx, ry, rz, vx, vy, vz, t0_unix, minutes=90, step_s=60):
    """Propagate ECI forward `minutes` min at `step_s` intervals, return [[lon, lat], ...]."""
    points = []
    crx, cry, crz, cvx, cvy, cvz = rx, ry, rz, vx, vy, vz
    t = t0_unix
    for _ in range(minutes * 60 // step_s + 1):
        lat, lon, _ = _eci_to_geo(crx, cry, crz, t)
        points.append([round(lon, 4), round(lat, 4)])
        crx, cry, crz, cvx, cvy, cvz = _rk4_step(crx, cry, crz, cvx, cvy, cvz, step_s)
        t += step_s
    return points


def _split_antimeridian(path: list) -> list:
    """Split a lon/lat path at ±180° antimeridian crossings."""
    if len(path) < 2:
        return [path]
    segments = []
    cur = [path[0]]
    for i in range(1, len(path)):
        if abs(path[i][0] - path[i-1][0]) > 180:
            segments.append(cur)
            cur = [path[i]]
        else:
            cur.append(path[i])
    segments.append(cur)
    return [s for s in segments if len(s) >= 2]


# ── Endpoints ──────────────────────────────────────────────────────────────

@router.get("/api/visualization/snapshot", response_model=SnapshotResponse)
async def get_snapshot(request: Request):
    loop = asyncio.get_event_loop()
    snap = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.get_snapshot,
    )
    satellites = [
        SatelliteSnapshot(
            id=s.id, lat=s.lat, lon=s.lon,
            fuel_kg=s.fuel_kg, status=s.status,
            uptime_pct=round(s.uptime_pct, 2),
        )
        for s in snap.satellites
    ]
    debris_cloud = [
        [d.id, round(d.lat, 4), round(d.lon, 4), round(d.alt_km, 2)]
        for d in snap.debris
    ]
    return SnapshotResponse(
        timestamp=datetime.fromtimestamp(snap.timestamp, tz=timezone.utc),
        satellites=satellites,
        debris_cloud=debris_cloud,
    )


@router.get("/api/visualization/tracks")
async def get_tracks(request: Request):
    """Return predicted 90-min ground track for each satellite (60s steps, J2+RK4)."""
    loop = asyncio.get_event_loop()
    snap = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.get_snapshot,
    )
    now = time.time()
    tracks = []
    for s in snap.satellites:
        # Skip if ECI state is zero (not yet ingested)
        if s.rx == 0 and s.ry == 0 and s.rz == 0:
            continue
        predicted_raw = _predict_track(s.rx, s.ry, s.rz, s.vx, s.vy, s.vz, now)
        predicted = _split_antimeridian(predicted_raw)
        tracks.append({
            "id": s.id,
            "status": s.status,
            "predicted": predicted,   # list of segments, each [[lon,lat],...]
        })
    return {"tracks": tracks}


@router.get("/api/visualization/cdms")
async def get_cdms(request: Request):
    """Return active Conjunction Data Messages."""
    loop = asyncio.get_event_loop()
    cdms = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.get_active_cdms,
    )
    return {
        "cdms": [
            {
                "sat_id":       c.sat_id,
                "deb_id":       c.deb_id,
                "tca_minutes":  round(c.tca_minutes, 2),
                "miss_dist_km": round(c.miss_dist_km, 4),
                "rel_x": c.rel_x, "rel_y": c.rel_y, "rel_z": c.rel_z,
                "critical": c.critical,
            }
            for c in cdms
        ]
    }


@router.get("/api/visualization/burns")
async def get_burns(request: Request):
    """Return scheduled burn timeline for all satellites."""
    loop = asyncio.get_event_loop()
    burns = await loop.run_in_executor(
        request.app.state.executor,
        request.app.state.engine.get_scheduled_burns,
    )
    return {
        "burns": [
            {
                "sat_id":         b.sat_id,
                "burn_id":        b.burn_id,
                "burn_time_unix": b.burn_time_unix,
                "executed":       b.executed,
            }
            for b in burns
        ]
    }
