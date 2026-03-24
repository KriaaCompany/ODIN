#!/usr/bin/env python3
"""
ODIN Live Data Feeder — N2YO REST API
======================================
Fetches current TLEs from N2YO, propagates to *now* with sgp4, and
continuously ingests ECI state vectors into the running ODIN backend.

N2YO TLEs are refreshed every TLE_TTL_HOURS (default 6 h); propagation
runs every INTERVAL seconds (default 30 s) between refreshes, so the
backend always sees positions accurate to within a few seconds.

Usage:
    python3 data/live_feed.py --apikey YOUR_N2YO_KEY
    python3 data/live_feed.py --apikey YOUR_N2YO_KEY --backend http://localhost:8001 --interval 15

Requirements:  pip install requests sgp4
"""

import argparse
import datetime
import json
import math
import sys
import time
from pathlib import Path
from typing import Optional

try:
    import requests
except ImportError:
    sys.exit("Missing: pip install requests sgp4")

try:
    from sgp4.api import Satrec, jday
except ImportError:
    sys.exit("Missing: pip install sgp4")

# ── Curated NORAD IDs ──────────────────────────────────────────────────────
# ISS (~420 km, 51.6° inclination) — primary test satellite
ACTIVE_NORAD_IDS: list[tuple[int, str]] = [
    (25544, "ISS"),
]

# Kosmos-1408 debris — Nov 2021 Russian ASAT test, ~440–550 km altitude
# ISS actually had to dodge several of these; good conjunction test candidates
KOSMOS1408_DEBRIS_NORAD_IDS: list[tuple[int, str]] = [
    (49044, "KOSMOS-1408-DEB"),
    (49051, "KOSMOS-1408-DEB"),
    (49057, "KOSMOS-1408-DEB"),
    (49063, "KOSMOS-1408-DEB"),
    (49069, "KOSMOS-1408-DEB"),
    (49075, "KOSMOS-1408-DEB"),
    (49081, "KOSMOS-1408-DEB"),
    (49087, "KOSMOS-1408-DEB"),
    (49093, "KOSMOS-1408-DEB"),
    (49099, "KOSMOS-1408-DEB"),
    (49105, "KOSMOS-1408-DEB"),
    (49111, "KOSMOS-1408-DEB"),
    (49117, "KOSMOS-1408-DEB"),
    (49123, "KOSMOS-1408-DEB"),
    (49129, "KOSMOS-1408-DEB"),
    (49135, "KOSMOS-1408-DEB"),
    (49141, "KOSMOS-1408-DEB"),
    (49147, "KOSMOS-1408-DEB"),
    (49153, "KOSMOS-1408-DEB"),
    (49159, "KOSMOS-1408-DEB"),
]

ALL_OBJECTS = [(nid, name, "SATELLITE") for nid, name in ACTIVE_NORAD_IDS] + [
    (nid, name, "DEBRIS") for nid, name in KOSMOS1408_DEBRIS_NORAD_IDS
]

# ── Constants ─────────────────────────────────────────────────────────────
N2YO_BASE = "https://api.n2yo.com/rest/v1/satellite"
TLE_TTL_HOURS = 6  # Re-fetch TLEs this often
R_E = 6378.137

# ── TLE cache ─────────────────────────────────────────────────────────────


class TLECache:
    """
    Fetches TLEs from N2YO and caches them in memory + a local JSON file.
    A single TLE fetch = 1 N2YO transaction.
    """

    CACHE_FILE = Path(__file__).parent / ".tle_cache.json"

    def __init__(self, apikey: str):
        self.apikey = apikey
        self._cache: dict[int, dict] = {}  # norad_id → {line1, line2, fetched_at}
        self._load_disk_cache()

    def _load_disk_cache(self):
        if self.CACHE_FILE.exists():
            try:
                raw = json.loads(self.CACHE_FILE.read_text())
                self._cache = {int(k): v for k, v in raw.items()}
                print(
                    f"[cache] Loaded {len(self._cache)} cached TLEs from {self.CACHE_FILE.name}"
                )
            except Exception:
                self._cache = {}

    def _save_disk_cache(self):
        self.CACHE_FILE.write_text(json.dumps(self._cache, indent=2))

    def _is_stale(self, entry: dict) -> bool:
        age_h = (time.time() - entry["fetched_at"]) / 3600
        return age_h >= TLE_TTL_HOURS

    def _fetch_one(self, norad_id: int, name: str) -> Optional[dict]:
        url = f"{N2YO_BASE}/tle/{norad_id}&apiKey={self.apikey}"
        try:
            r = requests.get(url, timeout=15)
            r.raise_for_status()
            data = r.json()
        except Exception as e:
            print(f"  [n2yo] FAILED {name} ({norad_id}): {e}")
            return None

        tle_str: str = data.get("tle", "")
        if not tle_str.strip():
            print(
                f"  [n2yo] No TLE returned for {name} ({norad_id}) — may have decayed"
            )
            return None

        parts = [
            l.strip() for l in tle_str.replace("\r", "\n").split("\n") if l.strip()
        ]
        if len(parts) < 2:
            print(f"  [n2yo] Malformed TLE for {name} ({norad_id})")
            return None

        line1, line2 = parts[0], parts[1]
        sat_name = data.get("info", {}).get("satname", name)
        return {
            "line1": line1,
            "line2": line2,
            "name": sat_name,
            "fetched_at": time.time(),
        }

    def refresh(self, objects: list[tuple[int, str, str]]) -> int:
        """Fetch / refresh stale TLEs. Returns count of successful fetches."""
        to_fetch = [
            (nid, nm, tp)
            for nid, nm, tp in objects
            if nid not in self._cache or self._is_stale(self._cache[nid])
        ]
        if not to_fetch:
            print("[cache] All TLEs are fresh — skipping N2YO fetch")
            return 0

        print(f"[n2yo] Fetching {len(to_fetch)} TLEs ...")
        fetched = 0
        for nid, nm, _ in to_fetch:
            entry = self._fetch_one(nid, nm)
            if entry:
                self._cache[nid] = entry
                fetched += 1
                print(f"  OK  {entry['name']:<30} ({nid})")
            time.sleep(0.15)  # ~7 req/s — well within rate limits

        self._save_disk_cache()
        print(f"[n2yo] Fetched {fetched}/{len(to_fetch)} TLEs")
        return fetched

    def get(self, norad_id: int) -> Optional[dict]:
        return self._cache.get(norad_id)


# ── SGP4 propagation ──────────────────────────────────────────────────────


def propagate_now(line1: str, line2: str) -> Optional[tuple[list[float], list[float]]]:
    """Propagate TLE to current UTC. Returns (r_km, v_km_s) or None on error."""
    try:
        sat = Satrec.twoline2rv(line1, line2)
        now = datetime.datetime.now(datetime.timezone.utc)
        jd, fr = jday(
            now.year,
            now.month,
            now.day,
            now.hour,
            now.minute,
            now.second + now.microsecond / 1e6,
        )
        e, r, v = sat.sgp4(jd, fr)
        if e != 0:
            return None  # decayed or error

        # Altitude sanity check — skip if below 200 km or above 2000 km
        alt = math.sqrt(r[0] ** 2 + r[1] ** 2 + r[2] ** 2) - R_E
        if alt < 200 or alt > 2000:
            return None

        return list(r), list(v)
    except Exception:
        return None


# ── Backend POST ──────────────────────────────────────────────────────────


def wait_for_backend(backend: str, timeout_s: int = 60) -> bool:
    """Poll /health until the backend is up. Returns False if timeout exceeded."""
    url = f"{backend.rstrip('/')}/health"
    deadline = time.time() + timeout_s
    print(f"  [backend] Waiting for backend at {url} ...", end=" ", flush=True)
    while time.time() < deadline:
        try:
            r = requests.get(url, timeout=3)
            if r.status_code == 200:
                print("UP")
                return True
        except Exception:
            pass
        time.sleep(2)
    print("TIMEOUT")
    return False


def post_telemetry(backend: str, objects: list[dict]) -> bool:
    """POST a TelemetryBatch then advance simulation 1 step to trigger CDM scan."""
    base = backend.rstrip("/")
    now_iso = datetime.datetime.now(datetime.timezone.utc).isoformat()
    payload = {"timestamp": now_iso, "objects": objects}

    # Step 1: ingest
    for attempt in range(1, 4):
        try:
            r = requests.post(f"{base}/api/telemetry", json=payload, timeout=15)
            r.raise_for_status()
            resp = r.json()
            print(f"  [backend] ingested={resp.get('processed_count', '?')}")
            break
        except Exception as e:
            print(f"  [backend] telemetry attempt {attempt}/3 failed: {e}")
            if attempt < 3:
                time.sleep(2)
    else:
        return False

    # Step 2: advance sim by 60 s — this triggers run_conjunction_scan()
    try:
        r = requests.post(
            f"{base}/api/simulate/step", json={"step_seconds": 60}, timeout=30
        )
        r.raise_for_status()
        resp = r.json()
        print(
            f"  [backend] step OK  collisions={resp.get('collisions_detected', '?')}"
            f"  maneuvers={resp.get('maneuvers_executed', '?')}"
        )
    except Exception as e:
        print(f"  [backend] simulate/step failed: {e}")

    # Step 3: read snapshot for CDM count
    try:
        r = requests.get(f"{base}/api/visualization/snapshot", timeout=10)
        r.raise_for_status()
        snap = r.json()
        sats = snap.get("satellites", [])
        cdm_sats = [
            s for s in sats if s.get("status") in ("WARNING", "CRITICAL", "MANEUVERING")
        ]
        print(
            f"  [backend] snapshot  sats={len(sats)}  debris={len(snap.get('debris_cloud', []))}  flagged={len(cdm_sats)}"
        )
        for s in cdm_sats:
            print(f"    ! {s['id']}  status={s['status']}  fuel={s['fuel_kg']:.1f} kg")
    except Exception as e:
        print(f"  [backend] snapshot failed: {e}")

    return True


# ── Main loop ─────────────────────────────────────────────────────────────


def build_batch(cache: TLECache, objects: list[tuple[int, str, str]]) -> list[dict]:
    batch = []
    ok = failed = decayed = 0
    for norad_id, name, obj_type in objects:
        entry = cache.get(norad_id)
        if not entry:
            failed += 1
            continue

        result = propagate_now(entry["line1"], entry["line2"])
        if result is None:
            decayed += 1
            continue

        r, v = result
        batch.append(
            {
                "id": f"{entry['name']}-{norad_id}".replace(" ", "_").replace(",", "_"),
                "type": obj_type,
                "r": {"x": r[0], "y": r[1], "z": r[2]},
                "v": {"x": v[0], "y": v[1], "z": v[2]},
            }
        )
        ok += 1

    print(f"  [sgp4]  propagated={ok}  no_tle={failed}  decayed/OOB={decayed}")
    return batch


def inject_close_approach(batch: list[dict]) -> list[dict]:
    """
    Find ISS in the batch and inject a synthetic debris object 2 km ahead of it
    (prograde, same orbital plane). This guarantees a CDM warning within minutes
    of simulation time — useful for end-to-end testing of the conjunction pipeline.
    """
    iss = next((o for o in batch if o["type"] == "SATELLITE"), None)
    if iss is None:
        print("  [test] No satellite in batch — skipping close-approach injection")
        return batch
    print(f"  [test] Using {iss['id']} as reference satellite")

    r = iss["r"]
    v = iss["v"]

    # Unit prograde vector
    v_mag = math.sqrt(v["x"] ** 2 + v["y"] ** 2 + v["z"] ** 2)
    v_hat = {"x": v["x"] / v_mag, "y": v["y"] / v_mag, "z": v["z"] / v_mag}

    # Place debris 2 km ahead in the prograde direction (guaranteed close approach)
    offset_km = 2.0
    debris = {
        "id": "TEST-CLOSE-DEB-0001",
        "type": "DEBRIS",
        "r": {
            "x": r["x"] + v_hat["x"] * offset_km,
            "y": r["y"] + v_hat["y"] * offset_km,
            "z": r["z"] + v_hat["z"] * offset_km,
        },
        # Same velocity as ISS → relative velocity ≈ 0, stays close for the full 24h window
        "v": {"x": v["x"], "y": v["y"], "z": v["z"]},
    }
    print(f"  [test] Injected {debris['id']} 2 km prograde of ISS")
    return batch + [debris]


def run(
    apikey: str, backend: str, interval: int, once: bool = False, test: bool = False
):
    cache = TLECache(apikey)

    print(
        f"\nODIN Live Feed  |  backend={backend}  interval={interval}s  objects={len(ALL_OBJECTS)}"
    )
    if test:
        print("  [test] Close-approach injection ENABLED — expect cdm_warnings > 0")
    print("=" * 70)

    iteration = 0
    while True:
        ts = datetime.datetime.now(datetime.timezone.utc).strftime("%H:%M:%S")
        print(f"\n[{ts}] Iteration {iteration}")

        cache.refresh(ALL_OBJECTS)

        batch = build_batch(cache, ALL_OBJECTS)
        if test:
            batch = inject_close_approach(batch)

        if batch:
            post_telemetry(backend, batch)
        else:
            print("  [warn] No objects to send — check API key and NORAD IDs")

        if once:
            break

        iteration += 1
        print(f"  Sleeping {interval}s ...")
        time.sleep(interval)


# ── Entry point ───────────────────────────────────────────────────────────


def main():
    parser = argparse.ArgumentParser(description="ODIN live data feeder via N2YO API")
    parser.add_argument("--apikey", required=True, help="N2YO API key")
    parser.add_argument(
        "--backend", default="http://localhost:8001", help="ODIN backend URL"
    )
    parser.add_argument(
        "--interval", default=30, type=int, help="Seconds between cycles (default 30)"
    )
    parser.add_argument("--once", action="store_true", help="Single cycle then exit")
    parser.add_argument(
        "--no-wait", action="store_true", help="Don't wait for backend to come up"
    )
    parser.add_argument(
        "--test",
        action="store_true",
        help="Inject synthetic debris 2 km from ISS to force a CDM warning",
    )
    args = parser.parse_args()

    if not args.no_wait:
        if not wait_for_backend(args.backend):
            sys.exit(
                "Backend unreachable — start uvicorn first, or pass --no-wait to skip"
            )

    run(args.apikey, args.backend, args.interval, once=args.once, test=args.test)


if __name__ == "__main__":
    main()
