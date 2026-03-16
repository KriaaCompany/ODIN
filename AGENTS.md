# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ODIN is the team's submission for **National Space Hackathon 2026** (IIT Delhi). The system to build is an **Autonomous Constellation Manager (ACM)** — a backend + frontend suite for orbital debris avoidance and constellation management.

Full spec: `docs/NSH_PS.pdf`

## Deployment

- **Hard requirement**: A `Dockerfile` at repo root using base image `ubuntu:22.04`
- API must bind to `0.0.0.0:8000` (not localhost)
- Docker must expose port `8000`

## Backend API (Port 8000)

RESTful API. All timestamps are ISO 8601 UTC.

### Endpoints

**POST /api/telemetry** — Ingest state vectors (position in km, velocity in km/s, ECI frame)
```json
{ "timestamp": "...", "objects": [{ "id": "DEB-99421", "type": "DEBRIS", "r": {"x":0,"y":0,"z":0}, "v": {"x":0,"y":0,"z":0} }] }
// Response: { "status": "ACK", "processed_count": 1, "active_cdm_warnings": 3 }
```

**POST /api/maneuver/schedule** — Schedule evasion/recovery burns
```json
{ "satelliteId": "SAT-Alpha-04", "maneuver_sequence": [{ "burn_id": "...", "burnTime": "...", "deltaV_vector": {"x":0,"y":0,"z":0} }] }
// Response 202: { "status": "SCHEDULED", "validation": { "ground_station_los": true, "sufficient_fuel": true, "projected_mass_remaining_kg": 548.12 } }
```

**POST /api/simulate/step** — Advance simulation time
```json
{ "step_seconds": 3600 }
// Response: { "status": "STEP_COMPLETE", "new_timestamp": "...", "collisions_detected": 0, "maneuvers_executed": 2 }
```

**GET /api/visualization/snapshot** — Optimized frontend data feed
```json
// Response: { "timestamp": "...", "satellites": [{"id":"...","lat":0,"lon":0,"fuel_kg":0,"status":"NOMINAL"}], "debris_cloud": [["DEB-99421", lat, lon, alt]] }
```

## Physics Engine

### Constants
- Earth gravitational parameter: `µ = 398600.4418 km³/s²`
- Earth radius: `R_E = 6378.137 km`
- J2 coefficient: `J2 = 1.08263e-3`
- Standard gravity: `g0 = 9.80665 m/s²`

### Coordinate Systems
- **ECI (J2000)**: All state vectors `[x, y, z, vx, vy, vz]` (km, km/s)
- **RTN frame**: Radial (toward Earth center), Transverse (velocity direction), Normal (orbital plane normal). Used for maneuver planning — must rotate ΔV back to ECI before API submission.

### Orbital Propagation
Must implement **J2 perturbation** (not pure Keplerian). ODE:
```
d²r/dt² = -(µ/|r|³)·r + a_J2
a_J2 = (3/2)·J2·µ·RE²/|r|⁵ · [x(5z²/|r|²-1), y(5z²/|r|²-1), z(5z²/|r|²-3)]
```
Use **Runge-Kutta 4th Order (RK4)** for numerical integration.

### Conjunction Detection
- Collision threshold: `|r_sat - r_deb| < 0.100 km` (100 meters)
- Must predict conjunctions up to **24 hours** ahead
- **Must use spatial indexing** (e.g., k-d tree, BVH) — O(N²) brute force will fail grading

### Spacecraft Constants (all satellites identical)
| Parameter | Value |
|---|---|
| Dry mass | 500.0 kg |
| Initial propellant mass | 50.0 kg (wet mass = 550.0 kg) |
| Specific impulse (Isp) | 300.0 s |
| Max ΔV per burn | 15.0 m/s |
| Thruster cooldown | 600 s between burns |

Fuel consumption via Tsiolkovsky equation: `Δm = m_current · (1 - e^(-|Δv| / (Isp · g0)))`

### Station-Keeping
- Each satellite has a **Nominal Orbital Slot** (propagated along ideal unperturbed orbit)
- Nominal = within **10 km spherical radius** of slot
- Outside = Service Outage, uptime score degrades exponentially
- Every evasion maneuver must be paired with a **recovery burn** (phasing orbit or Hohmann transfer)

### EOL Management
- Fuel ≤ 5% → schedule final graveyard orbit maneuver

## Communication Constraints

- **Line-of-sight (LOS)** to a ground station required to uplink any maneuver command
- **Signal latency**: 10 seconds — burns cannot be scheduled earlier than `sim_time + 10s`
- **Blackout zones**: System must predict and pre-upload maneuver sequences before satellite leaves last ground station coverage

### Ground Station Network (`ground_stations.csv`)
| ID | Name | Lat | Lon | Elev (m) | Min Elev Angle (°) |
|---|---|---|---|---|---|
| GS-001 | ISTRAC_Bengaluru | 13.0333 | 77.5167 | 820 | 5.0 |
| GS-002 | Svalbard_Sat_Station | 78.2297 | 15.4077 | 400 | 5.0 |
| GS-003 | Goldstone_Tracking | 35.4266 | -116.8900 | 1000 | 10.0 |
| GS-004 | Punta_Arenas | -53.1500 | -70.9167 | 30 | 5.0 |
| GS-005 | IIT_Delhi_Ground_Node | 28.5450 | 77.1926 | 225 | 15.0 |
| GS-006 | McMurdo_Station | -77.8463 | 166.6682 | 10 | 5.0 |

## Frontend: "Orbital Insight" Dashboard

Must render **50+ satellites** and **10,000+ debris objects** at **60 FPS**. Use Canvas API or WebGL (PixiJS, Deck.gl, or Three.js — avoid DOM manipulation).

### Required Modules
1. **Ground Track Map** (Mercator): Real-time constellation markers, 90-min trailing path, 90-min predicted dashed trajectory, Terminator Line (day/night boundary)
2. **Conjunction Bullseye Plot** (Polar chart): Selected satellite at center, radial = TCA, color-coded risk (Green=safe, Yellow<5km, Red<1km)
3. **Telemetry & Resource Heatmaps**: Per-satellite fuel gauge (`m_fuel`), ΔV cost vs. collisions avoided graph
4. **Maneuver Timeline (Gantt)**: Burn blocks, 600s cooldown blocks, blackout zone flags

## Evaluation Weights
| Criterion | Weight |
|---|---|
| Safety Score (conjunctions avoided) | 25% |
| Fuel Efficiency (total ΔV) | 20% |
| Constellation Uptime (time in slot) | 15% |
| Algorithmic Speed (API performance) | 15% |
| UI/UX & Visualization | 15% |
| Code Quality & Logging | 10% |

## Branches
- `master` — main branch (use for PRs / final submission)
- `dev` — active development branch
