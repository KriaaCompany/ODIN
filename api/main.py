import concurrent.futures
import logging
import sys
import os
import time

# Add current directory to path so odin_engine.so/.pyd is found
_here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, _here)
# On Windows, MinGW runtime DLLs must be in a DLL search path
if os.name == "nt":
    os.add_dll_directory(_here)

from fastapi import FastAPI, Request
from contextlib import asynccontextmanager

from routes.telemetry import router as telemetry_router
from routes.maneuver import router as maneuver_router
from routes.simulate import router as simulate_router
from routes.visualization import router as viz_router

# ── Logging ───────────────────────────────────────────────────────────────
# Configure ODIN namespace loggers independently from uvicorn's access log.
_handler = logging.StreamHandler(sys.stdout)
_handler.setFormatter(logging.Formatter(
    fmt="%(asctime)s  %(levelname)-8s  %(name)s  %(message)s",
    datefmt="%Y-%m-%dT%H:%M:%SZ",
))
for _name in ("odin.main", "odin.telemetry", "odin.maneuver", "odin.simulate"):
    _log = logging.getLogger(_name)
    _log.setLevel(logging.INFO)
    _log.addHandler(_handler)
    _log.propagate = False

logger = logging.getLogger("odin.main")


# ── Raw ASGI timing middleware ─────────────────────────────────────────────
# Injects X-Process-Time-Ms into http.response.start before headers are sent.
class _TimingMiddleware:
    def __init__(self, app):
        self.app = app

    async def __call__(self, scope, receive, send):
        if scope["type"] != "http":
            await self.app(scope, receive, send)
            return
        t0 = time.perf_counter()

        async def send_with_timing(message):
            if message["type"] == "http.response.start":
                headers = list(message.get("headers", []))
                ms = (time.perf_counter() - t0) * 1000
                headers.append((b"x-process-time-ms", f"{ms:.2f}".encode()))
                message = {**message, "headers": headers}
            await send(message)

        await self.app(scope, receive, send_with_timing)


@asynccontextmanager
async def lifespan(app: FastAPI):
    import odin_engine
    app.state.engine = odin_engine.SimulationState()
    app.state.executor = concurrent.futures.ThreadPoolExecutor(max_workers=4)
    logger.info("ODIN engine initialised — SimulationState ready")
    yield
    app.state.executor.shutdown(wait=False)
    logger.info("ODIN engine shutdown complete")


app = FastAPI(title="ODIN ACM", version="1.0.0", lifespan=lifespan)
app.add_middleware(_TimingMiddleware)  # type: ignore[arg-type]

app.include_router(telemetry_router)
app.include_router(maneuver_router)
app.include_router(simulate_router)
app.include_router(viz_router)


@app.get("/health")
async def health():
    return {"status": "ok"}
