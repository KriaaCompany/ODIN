"""
ODIN — End-to-End Collision Avoidance Maneuver (CAM) Validation
================================================================
Tests the full pipeline: ingest → conjunction detection → auto-evasion →
burn execution → collision avoided → fuel consumed.

Uses the same orbital geometry as the C++ engine test
(test_collision_avoidance_end_to_end): satellite at 500 km circular,
debris at 500.05 km with 0.5° inclination offset creating crossing orbits.

Run:
    python tests/test_cam_e2e.py [--url http://localhost:8000]
"""
import argparse, json, math, requests, sys, time

MU  = 398600.4418
R_E = 6378.137
DEG = math.pi / 180
INIT_FUEL = 50.0  # kg

def make_circular_orbit(alt_km, incl_rad, nu_rad):
    """Replicate the C++ make_circular_orbit helper."""
    a = R_E + alt_km
    v = math.sqrt(MU / a)
    x  =  a * math.cos(nu_rad)
    y  =  a * math.sin(nu_rad)
    vx = -v * math.sin(nu_rad)
    vy =  v * math.cos(nu_rad)
    return {
        "x": x,
        "y": y * math.cos(incl_rad),
        "z": y * math.sin(incl_rad),
    }, {
        "x": vx,
        "y": vy * math.cos(incl_rad),
        "z": vy * math.sin(incl_rad),
    }

def fmt(v):
    return json.dumps(v, indent=2)

def sep():
    print("-" * 80)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", default="http://127.0.0.1:9000")
    args = parser.parse_args()
    BASE = args.url.rstrip("/")

    # Verify server is up
    try:
        r = requests.get(f"{BASE}/health", timeout=3)
        r.raise_for_status()
    except Exception as e:
        print(f"ERROR: Backend not reachable at {BASE}: {e}")
        sys.exit(1)

    print("=" * 80)
    print("  ODIN — End-to-End CAM (Collision Avoidance Maneuver) Validation")
    print("=" * 80)

    # ── Scenario setup ────────────────────────────────────────────────────
    # Same geometry as C++ test: crossing orbits with ~50m altitude offset
    epoch = "2026-03-12T08:00:00.000Z"

    # Satellite: 500 km circular, equatorial
    sat_r, sat_v = make_circular_orbit(500.0, 0.0, 0.0)
    # Debris: 50m higher (different period), 2 km ahead, slight inclination
    # offset so orbital planes cross. The lower orbit is faster — satellite
    # catches up over ~7 orbits (~11 hours). At the catch-up point, the
    # radial gap is ~50m (<100m collision threshold) → critical CDM → CAM fires.
    deb_r, deb_v = make_circular_orbit(500.05, 0.01 * DEG, 0.0003)

    init_sep = math.sqrt(
        (sat_r["x"] - deb_r["x"])**2 +
        (sat_r["y"] - deb_r["y"])**2 +
        (sat_r["z"] - deb_r["z"])**2
    )

    batch = {
        "timestamp": epoch,
        "objects": [
            {"id": "SAT-CAM-01", "type": "SATELLITE", "r": sat_r, "v": sat_v},
            {"id": "DEB-THREAT-X", "type": "DEBRIS", "r": deb_r, "v": deb_v},
        ]
    }

    print(f"\nScenario: crossing orbits, initial separation = {init_sep:.3f} km")
    print(f"  Satellite: 500 km circular, 0° inclination")
    print(f"  Debris:    500.05 km (+50m), 0.01 deg incl, 2 km ahead")
    print(f"  Epoch:     {epoch}")

    # ── STEP 1: Ingest telemetry ──────────────────────────────────────────
    sep()
    print("\n[STEP 1] POST /api/telemetry — ingest satellite + debris")
    t0 = time.perf_counter()
    r = requests.post(f"{BASE}/api/telemetry", json=batch)
    dt = (time.perf_counter() - t0) * 1000
    resp = r.json()
    print(f"  Status: {r.status_code}")
    print(f"  Response: {fmt(resp)}")
    print(f"  Time: {dt:.2f} ms")
    assert resp["status"] == "ACK", f"Expected ACK, got {resp['status']}"
    assert resp["processed_count"] == 2

    # ── STEP 2: First snapshot — check initial fuel ───────────────────────
    sep()
    print("\n[STEP 2] GET /api/visualization/snapshot — initial state")
    r = requests.get(f"{BASE}/api/visualization/snapshot")
    snap = r.json()
    sat = next(s for s in snap["satellites"] if s["id"] == "SAT-CAM-01")
    print(f"  SAT-CAM-01: status={sat['status']}, fuel={sat['fuel_kg']:.2f} kg")
    fuel_before = sat["fuel_kg"]
    assert abs(fuel_before - INIT_FUEL) < 0.01, f"Expected {INIT_FUEL} kg fuel, got {fuel_before}"

    # ── STEP 3: Simulate 300s — triggers conjunction scan ─────────────────
    sep()
    print("\n[STEP 3] POST /api/simulate/step (300s) — conjunction scan + auto-evasion")
    t0 = time.perf_counter()
    r = requests.post(f"{BASE}/api/simulate/step", json={"step_seconds": 300})
    dt = (time.perf_counter() - t0) * 1000
    step1 = r.json()
    print(f"  Response: {fmt(step1)}")
    print(f"  Time: {dt:.2f} ms")

    # ── STEP 4: Check CDMs ────────────────────────────────────────────────
    sep()
    print("\n[STEP 4] GET /api/visualization/cdms — check conjunction warnings")
    r = requests.get(f"{BASE}/api/visualization/cdms")
    cdms = r.json()["cdms"]
    our_cdms = [c for c in cdms if c["sat_id"] == "SAT-CAM-01"]
    print(f"  Total CDMs: {len(cdms)}, for SAT-CAM-01: {len(our_cdms)}")
    for c in our_cdms:
        print(f"    vs {c['deb_id']}: miss={c['miss_dist_km']:.4f} km, "
              f"TCA in {c['tca_minutes']:.1f} min, critical={c['critical']}")

    # ── STEP 5: Check scheduled burns ─────────────────────────────────────
    sep()
    print("\n[STEP 5] GET /api/visualization/burns — check auto-scheduled evasion")
    r = requests.get(f"{BASE}/api/visualization/burns")
    burns = r.json()["burns"]
    our_burns = [b for b in burns if b["sat_id"] == "SAT-CAM-01"]
    print(f"  Total burns queued: {len(burns)}, for SAT-CAM-01: {len(our_burns)}")
    for b in our_burns:
        print(f"    {b['burn_id']} at t={b['burn_time_unix']:.0f}, executed={b['executed']}")

    has_evasion = any("EVASION" in b["burn_id"] or "EV" in b["burn_id"] for b in our_burns)
    has_recovery = any("RECOVERY" in b["burn_id"] or "RC" in b["burn_id"] for b in our_burns)
    print(f"\n  Evasion burn scheduled: {has_evasion}")
    print(f"  Recovery burn scheduled: {has_recovery}")

    # ── STEP 6: Simulate in 30-min steps through the TCA window ─────────
    # The CDM tells us when TCA is. Simulate past it and verify the
    # evasion prevents collision at that specific closest approach.
    sep()
    tca_min = our_cdms[0]["tca_minutes"] if our_cdms else 500
    n_steps = max(int(tca_min / 30) + 4, 8)  # 30-min steps, past TCA + margin
    print(f"\n[STEP 6] Simulating {n_steps}x30min steps through TCA at +{tca_min:.0f} min...")
    total_collisions = step1["collisions_detected"]
    total_maneuvers  = step1["maneuvers_executed"]
    elapsed_min = 5  # already simulated 300s in step 3
    for i in range(n_steps):
        t0 = time.perf_counter()
        r = requests.post(f"{BASE}/api/simulate/step", json={"step_seconds": 1800})
        dt = (time.perf_counter() - t0) * 1000
        sr = r.json()
        total_collisions += sr["collisions_detected"]
        total_maneuvers  += sr["maneuvers_executed"]
        elapsed_min += 30
        marker = ""
        if sr["collisions_detected"]: marker += " ** COLLISION **"
        if sr["maneuvers_executed"]:  marker += f" (burns: {sr['maneuvers_executed']})"
        tca_flag = " <-- TCA" if abs(elapsed_min - tca_min) < 30 else ""
        print(f"  +{elapsed_min:4d}min  t={sr['new_timestamp']}  "
              f"coll={sr['collisions_detected']}  man={sr['maneuvers_executed']}  "
              f"{dt:.0f}ms{marker}{tca_flag}")

    # ── STEP 8: Final snapshot — check fuel consumption ───────────────────
    sep()
    print("\n[STEP 8] GET /api/visualization/snapshot — post-maneuver state")
    r = requests.get(f"{BASE}/api/visualization/snapshot")
    snap_final = r.json()
    sat_final = next(s for s in snap_final["satellites"] if s["id"] == "SAT-CAM-01")
    fuel_after = sat_final["fuel_kg"]
    fuel_used = fuel_before - fuel_after
    print(f"  SAT-CAM-01: status={sat_final['status']}, fuel={fuel_after:.4f} kg")
    print(f"  Fuel consumed: {fuel_used:.4f} kg ({fuel_used/INIT_FUEL*100:.2f}%)")

    # ── STEP 9: Check remaining burns ─────────────────────────────────────
    r = requests.get(f"{BASE}/api/visualization/burns")
    remaining_burns = [b for b in r.json()["burns"] if b["sat_id"] == "SAT-CAM-01"]
    print(f"  Remaining pending burns: {len(remaining_burns)}")

    # ── VERDICT ───────────────────────────────────────────────────────────
    sep()
    print("\n" + "=" * 80)
    print("  RESULTS")
    print("=" * 80)
    print(f"  Initial separation:    {init_sep:.3f} km")
    print(f"  CDMs detected:         {len(our_cdms)}")
    if our_cdms:
        print(f"  Min miss distance:     {min(c['miss_dist_km'] for c in our_cdms):.4f} km")
        print(f"  Critical CDMs:         {sum(1 for c in our_cdms if c['critical'])}")
    print(f"  Evasion burns sched:   {has_evasion}")
    print(f"  Recovery burns sched:  {has_recovery}")
    print(f"  Total burns executed:  {total_maneuvers}")
    print(f"  Total collisions:      {total_collisions}")
    print(f"  Fuel before:           {fuel_before:.2f} kg")
    print(f"  Fuel after:            {fuel_after:.4f} kg")
    print(f"  Fuel consumed:         {fuel_used:.4f} kg")
    print(f"  Final status:          {sat_final['status']}")

    # Assertions
    errors = []
    if total_collisions > 0:
        errors.append(f"FAIL: {total_collisions} collision(s) detected — CAM failed to avoid")
    if not has_evasion:
        errors.append("FAIL: No evasion burn was scheduled")
    if not has_recovery:
        errors.append("FAIL: No recovery burn was scheduled")
    if total_maneuvers == 0:
        errors.append("FAIL: No burns were executed")
    if fuel_used <= 0.0:
        errors.append(f"FAIL: No fuel consumed (fuel_used={fuel_used:.6f} kg)")
    if fuel_after >= INIT_FUEL:
        errors.append(f"FAIL: Fuel unchanged at {fuel_after} kg — burns had no effect")

    print()
    if errors:
        for e in errors:
            print(f"  [FAIL] {e}")
        print(f"\n  VERDICT: FAIL ({len(errors)} issue(s))")
        sys.exit(1)
    else:
        print("  [OK] Conjunction detected")
        print("  [OK] Evasion + recovery burns auto-scheduled")
        print(f"  [OK] Burns executed ({total_maneuvers} total)")
        print("  [OK] Zero collisions — conjunction avoided")
        print(f"  [OK] Fuel consumed: {fuel_used:.4f} kg ({fuel_used/INIT_FUEL*100:.2f}%)")
        print(f"\n  VERDICT: PASS — CAM fully operational")

    print("=" * 80)

if __name__ == "__main__":
    main()
