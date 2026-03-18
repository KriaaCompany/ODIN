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

    def circular_orbit(alt_km: float, incl_deg: float, nu_deg: float):
        a      = R_E + alt_km
        incl   = math.radians(incl_deg)
        nu     = math.radians(nu_deg)
        v_circ = math.sqrt(MU / a)
        x   =  a       * math.cos(nu)
        y   =  a       * math.sin(nu) * math.cos(incl)
        z   =  a       * math.sin(nu) * math.sin(incl)
        vx  = -v_circ  * math.sin(nu)
        vy  =  v_circ  * math.cos(nu) * math.cos(incl)
        vz  =  v_circ  * math.cos(nu) * math.sin(incl)
        return x, y, z, vx, vy, vz

    batch = odin_engine.TelemetryBatchCpp()
    batch.timestamp = epoch
    objects = []

    # 5 constellation satellites at 500 km — spread in true anomaly
    sat_params = [
        (500, 28.5,   0), (500, 28.5,  72), (500, 28.5, 144),
        (500, 28.5, 216), (500, 28.5, 288),
    ]
    for i, (alt, incl, nu) in enumerate(sat_params):
        x, y, z, vx, vy, vz = circular_orbit(alt, incl, nu)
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
