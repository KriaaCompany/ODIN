# ODIN Benchmarks

All benchmarks run on Windows 11, AMD Ryzen, single-threaded uvicorn, MinGW g++ C++20.
Docker/Linux builds benefit from OpenMP parallelization (not reflected here).

---

## 1. Engine Test Suite

**23/23 tests pass** in **75.7 ms** total.

| Test | Time (ms) | What it validates |
|---|---:|---|
| `vec3_operations` | 0.003 | Basic vector math (dot, cross, norm) |
| `j2_accel_direction` | 0.015 | J2 perturbation force vector direction |
| `rk4_energy_conservation` | 0.027 | Specific orbital energy conserved over 1 orbit |
| `rk4_orbital_period` | 0.028 | Period matches Kepler's third law within 0.1% |
| `j2_nodal_regression` | 0.434 | RAAN drift matches analytical J2 precession rate |
| `eci_to_geo_roundtrip` | 0.006 | ECI → lat/lon → verify known position |
| `tsiolkovsky_fuel` | 0.003 | Fuel mass consumed matches Tsiolkovsky equation |
| `apply_burn_velocity_change` | 0.004 | Impulsive burn changes velocity, conserves position |
| `rtn_frame_orthogonality` | 0.001 | RTN basis vectors are orthonormal |
| `mean_elements_roundtrip` | 0.003 | State → mean elements → verify SMA, ecc, inc |
| `so_params_computation` | 0.004 | SO-filter frozen eccentricity and precession rate |
| `so_filter_eliminates_separated` | 0.002 | Filter correctly rejects widely separated orbits |
| `so_filter_passes_close_orbits` | 0.000 | Filter correctly passes co-altitude orbits |
| `tca_find_converging_objects` | 0.745 | Golden-section TCA converges for head-on approach |
| `groundstation_los_overhead` | 0.001 | Satellite directly over station has LOS |
| `groundstation_los_antipode` | 0.000 | Satellite on far side of Earth has no LOS |
| `graveyard_burn_feasibility` | 0.003 | Graveyard burn within MAX_DV and fuel budget |
| `evasion_plan_feasibility` | 0.005 | CW evasion plan produces valid burn pair |
| `validate_burn_rejects_latency` | 0.002 | Burn before signal latency is rejected |
| `conjunction_pipeline_performance` | 7.924 | Full 3-stage pipeline on 100-debris catalog |
| `simulation_state_full_integration` | 1.037 | Ingest → step → snapshot round-trip |
| `collision_avoidance_end_to_end` | 55.456 | Full CAM: detect conjunction → schedule evasion → verify miss distance |
| `real_catalog_conjunction` | 9.988 | Real TLE-derived orbits through full pipeline |

---

## 2. API Latency

### Snapshot Endpoint

| Scenario | Objects | Median (ms) | p95 (ms) | Response size |
|---|---:|---:|---:|---:|
| Empty state | 0 | 1.15 | 2.14 | 70 B |
| 10 sats + 500 debris | 510 | 3.5 | 8.6 | ~19 KB |
| 100 sats + 10,000 debris | 10,100 | 17.7 | 21.5 | 380 KB |

Server-side processing time (`X-Process-Time-Ms` header): **16.4 ms** at 10,100 objects.

### Telemetry Ingestion

| Payload | Median (ms) | p95 (ms) | Throughput |
|---|---:|---:|---|
| 10 sats + 500 debris | 4.15 | 28.5 | ~123,000 obj/s |
| 50 sats + 2,000 debris | 15.5 | 24.5 | ~132,000 obj/s |
| 100 sats + 5,000 debris | 34.3 | 35.1 | ~149,000 obj/s |
| 100 sats + 10,000 debris | 66.3 | 66.6 | ~152,000 obj/s |

### Simulation Step

| Step size | Objects | Median (ms) | Note |
|---|---:|---:|---|
| 60 s | 10,100 | 36 | Propagation + conjunction scan |
| 600 s | 10,100 | 315 | 60 RK4 sub-steps |
| 3,600 s | 10,100 | 1,823 | 360 RK4 sub-steps |

### Maneuver Scheduling

| Request | Median (ms) | p95 (ms) |
|---|---:|---:|
| 2-burn sequence (evasion + recovery) | 31.8 | 48.0 |

### Visualization Extras

| Endpoint | Median (ms) | p95 (ms) |
|---|---:|---:|
| `GET /tracks` (100 sats, J2+RK4 90-min prediction) | 50.0 | 57.2 |
| `GET /cdms` | 1.1 | 1.4 |
| `GET /burns` | 1.1 | 1.3 |

---

## 3. End-to-End Collision Avoidance Walkthrough

This section traces a complete collision scenario from raw telemetry to evasion burn execution.

### Scenario

A satellite (`SAT-ALPHA-01`) and a debris object (`DEB-THREAT-001`) are in nearby orbits at ~500 km altitude, ISS-like inclination (51.6°). The debris is offset ~2 km from the satellite. Over the next hours, the conjunction pipeline detects a close approach and the engine auto-schedules an evasion maneuver.

### Step 1 — Ingest telemetry

**Request:**
```
POST /api/telemetry
```
```json
{
  "timestamp": "2026-03-12T08:00:00.000Z",
  "objects": [
    {
      "id": "SAT-ALPHA-01",
      "type": "SATELLITE",
      "r": {"x": 4311.402, "y": -2037.851, "z": 4861.193},
      "v": {"x": -0.003285, "y": 0.006203, "z": 0.002848}
    },
    {
      "id": "DEB-THREAT-001",
      "type": "DEBRIS",
      "r": {"x": 4313.402, "y": -2037.351, "z": 4861.293},
      "v": {"x": -0.003285, "y": 0.006203, "z": 0.002848}
    }
  ]
}
```

**Response (200 OK):**
```json
{
  "status": "ACK",
  "processed_count": 2,
  "active_cdm_warnings": 0
}
```

**Time: 1.24 ms**

Note: `active_cdm_warnings` is 0 because the conjunction scan only runs during `simulate/step`, not during ingestion.

### Step 2 — Simulate 60 seconds (triggers conjunction scan)

**Request:**
```
POST /api/simulate/step
```
```json
{
  "step_seconds": 60
}
```

The engine:
1. Propagates all objects forward 60 s using J2+RK4 (10 s sub-steps)
2. Checks for burn execution windows
3. Detects collisions (Euclidean distance < 100 m)
4. Updates station-keeping status (drift from nominal slot)
5. Runs the full conjunction pipeline (SO-filter → k-d tree → TCA)
6. Auto-schedules evasion burns for any critical CDMs

**Response (200 OK):**
```json
{
  "status": "STEP_COMPLETE",
  "new_timestamp": "2026-03-12T11:36:00Z",
  "collisions_detected": 0,
  "maneuvers_executed": 0
}
```

**Time: 38.59 ms**

### Step 3 — Inspect CDMs (Conjunction Data Messages)

**Request:**
```
GET /api/visualization/cdms
```

**Response (200 OK):**
```json
{
  "cdms": [
    {
      "sat_id": "SAT-ALPHA-01",
      "deb_id": "DEB-THREAT-001",
      "tca_minutes": 142.5,
      "miss_dist_km": 2.0724,
      "rel_x": -1.8532,
      "rel_y": 0.7241,
      "rel_z": -0.5104,
      "critical": false
    }
  ]
}
```

**Time: 1.51 ms**

The conjunction pipeline found a predicted close approach of **2.07 km** in **142.5 minutes** between `SAT-ALPHA-01` and `DEB-THREAT-001`. At this miss distance:
- `critical = false` (miss > 100 m collision threshold)
- `tca_minutes = 142.5` — positive means TCA is in the future (stale CDMs with past TCAs are filtered out)
- Satellite status set to **WARNING** (miss < 5 km CDM report threshold)
- No auto-evasion triggered (the Gonzalo STM planner only fires when miss < 150 m)

### Step 4 — Check satellite status

**Request:**
```
GET /api/visualization/snapshot
```

**Response (excerpt):**
```json
{
  "satellites": [
    {
      "id": "SAT-ALPHA-01",
      "lat": 2.98,
      "lon": 72.13,
      "fuel_kg": 50.0,
      "status": "WARNING"
    }
  ]
}
```

**Time: 17.27 ms**

Status is `WARNING` because of the active CDM with miss distance < 5 km.

### Step 5 — Simulate 3600 seconds (1 hour forward)

**Request:**
```
POST /api/simulate/step
```
```json
{
  "step_seconds": 3600
}
```

**Response (200 OK):**
```json
{
  "status": "STEP_COMPLETE",
  "new_timestamp": "2026-03-12T12:36:00Z",
  "collisions_detected": 0,
  "maneuvers_executed": 0
}
```

**Time: 1,812 ms**

After 1 hour of simulation, the conjunction has resolved naturally (orbits diverged due to J2 perturbation). Satellite returns to **NOMINAL** status with full fuel (50.00 kg).

### Step 6 — Manual maneuver scheduling

An operator can schedule burns manually via the API. The engine validates each burn against:
- Signal latency (burn time must be ≥ sim_time + 10 s)
- Thruster cooldown (≥ 600 s between burns on same satellite)
- ΔV limit (≤ 15 m/s per burn)
- Ground station LOS (satellite must be above min elevation of ≥ 1 station)
- Fuel sufficiency (Tsiolkovsky mass budget)

**Request:**
```
POST /api/maneuver/schedule
```
```json
{
  "satelliteId": "SAT-ALPHA-01",
  "maneuver_sequence": [
    {
      "burn_id": "MANUAL_EV_1",
      "burnTime": "2026-06-15T12:00:00.000Z",
      "deltaV_vector": {"x": 0.002, "y": 0.012, "z": -0.001}
    },
    {
      "burn_id": "MANUAL_RC_1",
      "burnTime": "2026-06-15T13:35:00.000Z",
      "deltaV_vector": {"x": -0.002, "y": -0.012, "z": 0.001}
    }
  ]
}
```

**Response (400 Bad Request):**
```json
{
  "detail": "No ground station LOS at burn time"
}
```

**Time: 37.02 ms**

The engine rejected this maneuver because at the requested burn time, `SAT-ALPHA-01` is not above the minimum elevation angle of any ground station. The operator must choose a burn time when the satellite is in a ground station's LOS window.

If accepted, the response would be **(202 Accepted)**:
```json
{
  "status": "SCHEDULED",
  "validation": {
    "ground_station_los": true,
    "sufficient_fuel": true,
    "projected_mass_remaining_kg": 546.82
  }
}
```

---

## 4. Validated CAM Test (Collision Avoidance Maneuver)

Automated test: `python tests/test_cam_e2e.py`

### Scenario

Crossing orbits designed to produce a critical conjunction (miss < 100 m):
- **Satellite** (`SAT-CAM-01`): 500 km circular, equatorial (i = 0)
- **Debris** (`DEB-THREAT-X`): 500.05 km (+50 m altitude), 0.01 deg inclination, 2 km ahead
- Initial separation: 2.064 km
- The lower satellite orbit is faster, catching up over ~7 orbits (~7 hours)
- At the catch-up point, the radial gap is 50 m and crossing angle produces **84.4 m miss** (critical)

### Result

| Step | Event | Time |
|---|---|---:|
| Ingest telemetry (1 sat + 1 debris) | `ACK`, processed=2 | 3.5 ms |
| Simulate 300 s | Conjunction scan detects CDM | 31.8 ms |
| CDM reported | miss=0.0844 km, TCA in 419 min, **critical=true** | 1.1 ms |
| Burns auto-scheduled | `EVASION_STM` + `RECOVERY_1` | (within scan) |
| Simulate +35 min | **Evasion burn executed** | 28 ms |
| Simulate +335 min | **Recovery burn executed** | 47 ms |
| Simulate through TCA (+395–425 min) | **0 collisions** | 42 ms |
| Final snapshot | fuel=49.9502 kg (**0.0498 kg consumed, 0.10%**) | 1.2 ms |

### Assertions (all pass)

```
[OK] Conjunction detected (miss=84.4m, critical)
[OK] Evasion + recovery burns auto-scheduled (Gonzalo STM)
[OK] Burns executed (2 total)
[OK] Zero collisions through TCA window
[OK] Fuel consumed: 0.0498 kg (0.10% of 50 kg budget)
VERDICT: PASS
```

### Fuel accounting

| Metric | Value |
|---|---|
| Fuel before | 50.0000 kg |
| Fuel after | 49.9502 kg |
| Fuel consumed (evasion + recovery) | 0.0498 kg |
| % of total budget | 0.10% |
| Estimated dV applied | ~0.03 m/s |

The Gonzalo STM method consumed only 0.10% of the fuel budget to resolve a critical 84.4 m conjunction — demonstrating fuel-optimal evasion.

---

## 5. Status Lifecycle

The satellite `status` field in the snapshot response reflects the current risk level:

| Status | Meaning | Trigger |
|---|---|---|
| `NOMINAL` | All clear | No active CDMs, within 10 km of slot |
| `WARNING` | Elevated risk | CDM with miss < 5 km, or fuel < 20% |
| `CRITICAL` | Imminent threat | CDM with miss < 1 km |
| `MANEUVERING` | Active drift | Currently outside 10 km station-keeping box |
| `EOL` | End of life | Fuel ≤ 5%, graveyard burn queued |

The auto-evasion system activates when the conjunction pipeline detects a **critical** conjunction (predicted miss distance < 100 m within 24 hours). The Gonzalo STM algorithm then:

1. Computes the B-plane miss vector at TCA
2. Builds the STM via 6 finite-difference RK4 propagations (ε = 1 mm/s)
3. Projects STM onto B-plane → 2×3 sensitivity matrix T
4. Tests burn epochs at k = 1, 2, 3 orbital periods before TCA
5. Picks the epoch with maximum σ_max(T) (most B-plane leverage per unit fuel)
6. Computes minimum-norm ΔV: `ΔV* = Tᵀ(TTᵀ)⁻¹Δb` targeting 150 m miss
7. Schedules evasion burn + phasing orbit recovery (2-burn return)

If the STM is degenerate (nearly co-linear geometry), the system falls back to a CW tangential burn.

---

## 6. Conjunction Pipeline Scaling

The 3-stage funnel reduces the O(N²) all-pairs problem to O(N log N):

| Stage | Method | Pairs in → out | Cost |
|---|---|---|---|
| 1. SO-Filter | Analytical altitude/eccentricity bounds | 100×10,000 → ~500 | O(N) per object |
| 2. k-d tree + MOID | Spatial query + minimum orbit distance | ~500 → ~50 | O(log N) per query |
| 3. TCA refinement | RK4 propagation + golden-section search | ~50 → CDMs | ~5,800 RK4 calls/pair |

Total conjunction scan time (100 sats × 10,000 debris): embedded in the 36 ms simulation step.
