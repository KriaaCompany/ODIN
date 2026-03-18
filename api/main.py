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


@asynccontextmanager
async def lifespan(app: FastAPI):
    import odin_engine
    app.state.engine = odin_engine.SimulationState()
    app.state.executor = concurrent.futures.ThreadPoolExecutor(max_workers=4)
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
