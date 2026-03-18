import concurrent.futures
import sys
import os

# Add current directory to path so odin_engine.so/.pyd is found
_here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, _here)
# On Windows, MinGW runtime DLLs must be in a DLL search path
if os.name == "nt":
    os.add_dll_directory(_here)

from fastapi import FastAPI
from contextlib import asynccontextmanager

from routes.telemetry import router as telemetry_router
from routes.maneuver import router as maneuver_router
from routes.simulate import router as simulate_router
from routes.visualization import router as viz_router


def _seed_initial_telemetry(engine) -> None:
    """Ingest a synthetic LEO constellation + debris cloud so the frontend
    has something to render immediately on startup."""
    import math, time, odin_engine

    MU    = 398600.4418  # km³/s²
    R_E   = 6378.137     # km
    epoch = time.time()

    def circular_orbit(alt_km: float, incl_deg: float, nu_deg: float, raan_deg: float = 0.0):
        """ECI state vector for a circular orbit.
        RAAN rotates the ascending node around the Z axis."""
        a      = R_E + alt_km
        incl   = math.radians(incl_deg)
        nu     = math.radians(nu_deg)
        raan   = math.radians(raan_deg)
        v_circ = math.sqrt(MU / a)

        # Position/velocity in orbital plane (perifocal frame)
        xp  =  a       * math.cos(nu)
        yp  =  a       * math.sin(nu)
        vxp = -v_circ  * math.sin(nu)
        vyp =  v_circ  * math.cos(nu)

        # Rotate by inclination (around x-axis) then RAAN (around z-axis)
        cos_i, sin_i = math.cos(incl), math.sin(incl)
        cos_r, sin_r = math.cos(raan), math.sin(raan)

        x  =  cos_r * xp - sin_r * yp * cos_i
        y  =  sin_r * xp + cos_r * yp * cos_i
        z  =  yp * sin_i
        vx =  cos_r * vxp - sin_r * vyp * cos_i
        vy =  sin_r * vxp + cos_r * vyp * cos_i
        vz =  vyp * sin_i
        return x, y, z, vx, vy, vz

    batch = odin_engine.TelemetryBatchCpp()
    batch.timestamp = epoch
    objects = []

    # 5 constellation satellites — spread across different RAANs so they
    # appear globally distributed on the ground track map
    sat_params = [
        (500, 28.5,  0,   0),   # over equator, 0° RAAN
        (500, 28.5,  0,  72),   # shifted 72° RAAN
        (500, 28.5,  0, 144),   # shifted 144° RAAN
        (500, 28.5,  0, 216),   # shifted 216° RAAN
        (500, 28.5,  0, 288),   # shifted 288° RAAN
    ]
    for i, (alt, incl, nu, raan) in enumerate(sat_params):
        x, y, z, vx, vy, vz = circular_orbit(alt, incl, nu, raan)
        obj = odin_engine.TelemetryObject()
        obj.id   = f"ODIN-{i+1:02d}"
        obj.type = "SATELLITE"
        obj.rx, obj.ry, obj.rz = x, y, z
        obj.vx, obj.vy, obj.vz = vx, vy, vz
        objects.append(obj)

    # 200 debris objects spread across 400–900 km shell
    import random
    rng = random.Random(42)
    for i in range(200):
        alt  = rng.uniform(400, 900)
        incl = rng.uniform(0, 90)
        nu   = rng.uniform(0, 360)
        x, y, z, vx, vy, vz = circular_orbit(alt, incl, nu)
        obj = odin_engine.TelemetryObject()
        obj.id   = f"DEB-{i:04d}"
        obj.type = "DEBRIS"
        obj.rx, obj.ry, obj.rz = x, y, z
        obj.vx, obj.vy, obj.vz = vx, vy, vz
        objects.append(obj)

    batch.objects = objects
    engine.ingest_telemetry(batch)


@asynccontextmanager
async def lifespan(app: FastAPI):
    import odin_engine
    app.state.engine = odin_engine.SimulationState()
    app.state.executor = concurrent.futures.ThreadPoolExecutor(max_workers=4)
    _seed_initial_telemetry(app.state.engine)
    yield
    app.state.executor.shutdown(wait=False)


app = FastAPI(title="ODIN ACM", version="1.0.0", lifespan=lifespan)

app.include_router(telemetry_router)
app.include_router(maneuver_router)
app.include_router(simulate_router)
app.include_router(viz_router)


@app.get("/health")
async def health():
    return {"status": "ok"}
