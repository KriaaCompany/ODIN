#!/usr/bin/env python3
"""
Fetch real LEO orbital data from CelesTrak and convert to ECI state vectors.

Sources (public, no auth required):
  - COSMOS 2251 debris  (~1600 objects, ~800 km shell)
  - Fengyun-1C debris   (~3500 objects, ~800 km shell)
  - Iridium 33 debris   (~600 objects,  ~800 km shell)
  - Active LEO sats     (filtered to 400-700 km for realism)

Output: data/catalog.csv
  Columns: id, type, rx, ry, rz, vx, vy, vz, epoch_unix
  Units: km (position), km/s (velocity), seconds (epoch)

Usage:
  pip install sgp4 requests
  python3 data/fetch_catalog.py
"""

import csv
import datetime
import sys
import time
from pathlib import Path

try:
    import requests
except ImportError:
    sys.exit("Missing dependency: pip install requests sgp4")

try:
    from sgp4.api import Satrec, jday
except ImportError:
    sys.exit("Missing dependency: pip install sgp4")

# ── Configuration ────────────────────────────────────────────────────────────

# Fixed propagation epoch: 2026-03-16 00:00:00 UTC
EPOCH = datetime.datetime(2026, 3, 16, 0, 0, 0, tzinfo=datetime.timezone.utc)
EPOCH_UNIX = EPOCH.timestamp()

# CelesTrak GP data API (new endpoint as of 2022)
_GP = "https://celestrak.org/NORAD/elements/gp.php?GROUP={group}&FORMAT=tle"

DEBRIS_SOURCES = [
    (_GP.format(group="cosmos-2251-debris"), "COSMOS-2251"),
    (_GP.format(group="fengyun1c-debris"), "FENGYUN-1C"),
    (_GP.format(group="iridium-33-debris"), "IRIDIUM-33"),
]

SATELLITE_SOURCES = [
    (_GP.format(group="active"), "ACTIVE"),
]

# Altitude filter: only include objects in this LEO band (km)
ALT_MIN_KM = 400.0
ALT_MAX_KM = 1200.0
R_E = 6378.137  # km

# Max debris objects to include per source (keeps file size reasonable)
MAX_PER_DEBRIS_SOURCE = 2000
MAX_SATELLITES = 50

HEADERS = {
    "User-Agent": "ODIN-ACM/1.0 (NSH2026 IIT-Delhi; academic research contact: odin@kriaa.in)"
}

OUTPUT = Path(__file__).parent / "catalog.csv"

# ── TLE fetching ─────────────────────────────────────────────────────────────


def fetch_tles(url: str, label: str) -> list[tuple[str, str, str]]:
    print(f"  Fetching {label} from {url} ...", end=" ", flush=True)
    try:
        r = requests.get(url, headers=HEADERS, timeout=30)
        r.raise_for_status()
    except Exception as e:
        print(f"FAILED ({e})")
        return []

    lines = [l.strip() for l in r.text.splitlines() if l.strip()]
    tles = []
    i = 0
    while i + 2 < len(lines):
        if lines[i + 1].startswith("1 ") and lines[i + 2].startswith("2 "):
            tles.append((lines[i], lines[i + 1], lines[i + 2]))
            i += 3
        else:
            i += 1

    print(f"OK  ({len(tles)} TLEs)")
    return tles


# ── TLE → ECI conversion ─────────────────────────────────────────────────────


def tle_to_eci(name: str, line1: str, line2: str) -> dict | None:
    try:
        sat = Satrec.twoline2rv(line1, line2)
        jd, fr = jday(
            EPOCH.year, EPOCH.month, EPOCH.day, EPOCH.hour, EPOCH.minute, EPOCH.second
        )
        e, r, v = sat.sgp4(jd, fr)
        if e != 0:
            return None  # decayed or propagation error

        # Altitude filter
        alt = (r[0] ** 2 + r[1] ** 2 + r[2] ** 2) ** 0.5 - R_E
        if alt < ALT_MIN_KM or alt > ALT_MAX_KM:
            return None

        # Use NORAD catalog number from TLE line 1 (cols 3-7) as unique ID
        norad = line1[2:7].strip()
        unique_id = f"{name.strip().replace(',', '_')}-{norad}"

        return {
            "id": unique_id,
            "rx": r[0],
            "ry": r[1],
            "rz": r[2],
            "vx": v[0],
            "vy": v[1],
            "vz": v[2],
        }
    except Exception:
        return None


# ── Main ─────────────────────────────────────────────────────────────────────


def main():
    rows: list[dict] = []

    print(f"\nPropagation epoch: {EPOCH.isoformat()} (unix={EPOCH_UNIX:.0f})")
    print(f"Altitude filter:   {ALT_MIN_KM}-{ALT_MAX_KM} km\n")

    # -- Debris ---------------------------------------------------------------
    print("-- Debris sources --")
    for url, label in DEBRIS_SOURCES:
        tles = fetch_tles(url, label)
        converted = 0
        skipped = 0
        for name, l1, l2 in tles:
            if converted >= MAX_PER_DEBRIS_SOURCE:
                break
            rec = tle_to_eci(name, l1, l2)
            if rec:
                rec["type"] = "DEBRIS"
                rows.append(rec)
                converted += 1
            else:
                skipped += 1
        print(f"    -> kept {converted}, skipped {skipped} (decayed/out-of-band)")
        time.sleep(0.5)  # be polite to CelesTrak

    # -- Active satellites ----------------------------------------------------
    print("\n-- Satellite sources --")
    for url, label in SATELLITE_SOURCES:
        tles = fetch_tles(url, label)
        converted = 0
        skipped = 0
        for name, l1, l2 in tles:
            if converted >= MAX_SATELLITES:
                break
            rec = tle_to_eci(name, l1, l2)
            if rec:
                rec["type"] = "SATELLITE"
                rows.append(rec)
                converted += 1
            else:
                skipped += 1
        print(f"    -> kept {converted}, skipped {skipped} (decayed/out-of-band)")
        time.sleep(0.5)

    # ── Write CSV ─────────────────────────────────────────────────────────────
    print(f"\nWriting {len(rows)} objects -> {OUTPUT}")
    with open(OUTPUT, "w", newline="") as f:
        writer = csv.DictWriter(
            f,
            fieldnames=["id", "type", "rx", "ry", "rz", "vx", "vy", "vz", "epoch_unix"],
        )
        writer.writeheader()
        for row in rows:
            row["epoch_unix"] = f"{EPOCH_UNIX:.1f}"
            writer.writerow(row)

    debris_count = sum(1 for r in rows if r["type"] == "DEBRIS")
    sat_count = sum(1 for r in rows if r["type"] == "SATELLITE")
    print(f"Done.  Debris: {debris_count}  Satellites: {sat_count}  Total: {len(rows)}")


if __name__ == "__main__":
    main()
