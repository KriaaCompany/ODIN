# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ODIN is the team's submission for **National Space Hackathon 2026** (IIT Delhi). The system is an **Autonomous Constellation Manager (ACM)** for orbital debris avoidance and constellation management. Full spec: `docs/NSH_PS.pdf`.

## Tech Stack

- **Physics Engine**: C++ (C++20), compiled as a pybind11 `.so` shared library
- **REST API**: Python 3.11 + FastAPI (async, calls C++ via `run_in_executor` to release GIL)
- **Deployment**: Docker on `ubuntu:22.04`, port `8000`, bind to `0.0.0.0`
- **Build**: CMake + Ninja for C++; uvicorn for Python

Full backend implementation plan: `D:\_\Obsidian\batcave-vault\ODIN\Backend Plan.md`

## Repository Structure (Planned)

```
ODIN/
├── Dockerfile
├── CMakeLists.txt            ← builds odin_engine.so
├── requirements.txt
├── engine/                   ← C++ physics engine
│   ├── include/              ← types.hpp, propagator.hpp, conjunction.hpp, maneuver.hpp
│   ├── src/                  ← implementations + kdtree.cpp
│   └── bindings/python_bindings.cpp
├── api/                      ← FastAPI layer
│   ├── main.py
│   ├── routes/               ← telemetry.py, maneuver.py, simulate.py, visualization.py
│   ├── models/schemas.py
│   └── engine_bridge.py
├── data/ground_stations.csv
└── frontend/                 ← Vite + React (existing)
```

## Backend API (Port 8000)

All timestamps ISO 8601 UTC. All positions in km (ECI J2000), velocities in km/s.

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/telemetry` | POST | Ingest state vectors for satellites + debris |
| `/api/maneuver/schedule` | POST | Schedule evasion/recovery burn sequence |
| `/api/simulate/step` | POST | Advance simulation by N seconds |
| `/api/visualization/snapshot` | GET | Optimized snapshot for frontend |

### Key schema constraints
- `maneuver/schedule` response must include `ground_station_los` validation
- `debris_cloud` in snapshot uses flat tuple format `[ID, lat, lon, alt]` (payload compression)
- Burns cannot be scheduled earlier than `sim_time + 10s` (signal latency)

## Physics Engine (C++)

### Constants
```cpp
MU  = 398600.4418  // km³/s²
R_E = 6378.137     // km
J2  = 1.08263e-3
J3  = -2.53265e-6  // for SO-filter frozen eccentricity
G0  = 9.80665e-3   // km/s² (Tsiolkovsky)
```

### Orbital Propagation
- **Model**: J2 perturbation (mandatory) + RK4 fixed 10s steps for bulk propagation
- **TCA refinement**: Dormand-Prince RK45 with adaptive step + golden-section search
- **State vector**: 6D `[x, y, z, vx, vy, vz]` in ECI J2000

### Conjunction Detection Pipeline
Three-stage funnel (500k pairs → ~50 candidates):
1. **SO-Filter** (Stage 1): Short-Term Space Occupancy filter per `Short-Term Space Occupancy and Conjunction Filter.md` — replaces classical AP filter, 100× fewer false positives. Uses Cook's circle / J2-driven eccentricity vector analytically, solves quartic (Eq. 36) for radial bounds, buffers from Table 4.
2. **Orbit Path Filter** (Stage 2): k-d tree query + MOID check — O(log N)
3. **Time Filter** (Stage 3): RK4 propagation on survivors, 30s steps, then refine TCA

### Satellite Constants (all identical)
| Parameter | Value |
|---|---|
| Dry mass | 500.0 kg |
| Initial propellant | 50.0 kg |
| Isp | 300.0 s |
| Max ΔV per burn | 15.0 m/s |
| Cooldown between burns | 600 s |
| Collision threshold | 0.100 km (100 m) |
| Station-keeping radius | 10.0 km |

### Tsiolkovsky Fuel Depletion
```
Δm = m_current · (1 - exp(-|Δv_ms| / (Isp · g0_ms)))
```
Mass decreases after each burn — subsequent burns on same satellite are slightly more efficient.

### Maneuver Planning
- Prefer **prograde/retrograde** (T-direction in RTN) — cheapest for orbital period change
- Avoid out-of-plane (N-direction) burns — most expensive
- RTN → ECI rotation required before API submission
- Evasion + recovery pair mandatory; recovery targets return within 10 km slot

### EOL Policy
When `fuel_kg / 50.0 ≤ 0.05` (5%), schedule graveyard orbit burn and halt new maneuvers.

## Ground Station LOS

Satellite must be above `min_elev_angle` of at least one station for uplink. GMST conversion required (ECI ↔ ECEF).

| ID | Name | Lat | Lon | Min Elev (°) |
|---|---|---|---|---|
| GS-001 | ISTRAC_Bengaluru | 13.03 | 77.52 | 5.0 |
| GS-002 | Svalbard | 78.23 | 15.41 | 5.0 |
| GS-003 | Goldstone | 35.43 | -116.89 | 10.0 |
| GS-004 | Punta_Arenas | -53.15 | -70.92 | 5.0 |
| GS-005 | IIT_Delhi | 28.55 | 77.19 | 15.0 |
| GS-006 | McMurdo | -77.85 | 166.67 | 5.0 |

## Build Commands

### Local (Windows + MinGW via scoop)
```bash
# Configure (one-time)
cmake -B build -G "MinGW Makefiles" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER="C:/Users/krishna/scoop/apps/mingw/current/bin/g++.exe" \
  -DCMAKE_MAKE_PROGRAM="C:/Users/krishna/scoop/apps/mingw/current/bin/make.exe" \
  -Dpybind11_DIR="D:/_/Python/Python314/Lib/site-packages/pybind11/share/cmake/pybind11" \
  -DPython3_EXECUTABLE="D:/_/Python/Python314/python.exe"

# Build
"C:/Users/krishna/scoop/apps/mingw/current/bin/make.exe" -C build -j4

# Deploy locally (copy .pyd + MinGW runtime DLLs)
cp build/engine/odin_engine*.pyd api/
cp C:/Users/krishna/scoop/apps/mingw/current/bin/libgcc_s_seh-1.dll api/
cp C:/Users/krishna/scoop/apps/mingw/current/bin/libstdc++-6.dll api/
cp C:/Users/krishna/scoop/apps/mingw/current/bin/libwinpthread-1.dll api/

cd api && uvicorn main:app --host 127.0.0.1 --port 8000
```

### Docker (submission / Linux)
```bash
docker build -t odin . && docker run -p 8000:8000 odin
```

## Evaluation Priorities

| Weight | Criterion | Key Implementation |
|---|---|---|
| 25% | Safety (conjunctions avoided) | SO-filter must have zero false negatives (use Table 4 buffers) |
| 20% | Fuel efficiency | Minimize ΔV; prefer prograde; avoid plane changes |
| 15% | Constellation uptime | Fire recovery burns before 10 km drift |
| 15% | Algorithmic speed | SO-filter + OpenMP parallel propagation |
| 15% | UI/UX visualization | Snapshot < 10ms; compressed debris_cloud format |
| 10% | Code quality | Structured maneuver logging; clear module separation |

## Branches
- `master` — main branch (use for PRs / final submission)
- `dev` — active development branch

## Git Conventions
- Do **not** add `Co-Authored-By: Claude` to commits in this repo.
