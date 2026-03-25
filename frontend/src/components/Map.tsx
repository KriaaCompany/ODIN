import { useMemo, useRef, useState, useEffect } from 'react';
import { Map, useControl } from 'react-map-gl/maplibre';
import { MapboxOverlay } from '@deck.gl/mapbox';
import { ScatterplotLayer, SolidPolygonLayer, PathLayer } from '@deck.gl/layers';
import { HeatmapLayer } from '@deck.gl/aggregation-layers';
import { PathStyleExtension } from '@deck.gl/extensions';
import 'maplibre-gl/dist/maplibre-gl.css';
import type { SnapshotResponse } from '../api/client';

interface Props {
  snapshot: SnapshotResponse | null;
  selectedSatId: string | null;
  onSelectSat: (id: string | null) => void;
}

const INITIAL_VIEW_STATE = {
  longitude: 0, latitude: 20, zoom: 1.5, pitch: 0, bearing: 0,
};
const MAP_STYLE = 'https://basemaps.cartocdn.com/gl/dark-matter-nolabels-gl-style/style.json';
const HISTORY_INTERVAL_MS = 30_000;  // sample every 30s
const HISTORY_MAX         = 180;     // 180 × 30s = 90 min
const TRACKS_INTERVAL_MS  = 60_000;  // refresh predicted tracks every 60s

function buildNightPolygon(date: Date): [number, number][][] {
  const DEG = Math.PI / 180;
  const RAD = 180 / Math.PI;
  const start = Date.UTC(date.getUTCFullYear(), 0, 0);
  const doy   = (date.getTime() - start) / 86_400_000;
  const decl  = -23.45 * Math.cos(DEG * (360 / 365) * (doy + 10));
  const utcH  = date.getUTCHours() + date.getUTCMinutes() / 60 + date.getUTCSeconds() / 3600;
  const sunLon   = (12 - utcH) * 15;
  const declRad  = decl * DEG;

  if (Math.abs(decl) < 0.3) {
    const nl = ((sunLon + 180) % 360 + 360) % 360 - 180;
    return [[[nl-90,90],[nl+90,90],[nl+90,-90],[nl-90,-90]]];
  }
  const term: [number,number][] = [];
  for (let lon = -180; lon <= 180; lon += 2) {
    const dLon = (lon - sunLon) * DEG;
    term.push([lon, Math.atan2(-Math.cos(dLon), Math.tan(declRad)) * RAD]);
  }
  const poleLat = decl > 0 ? -90 : 90;
  return [[...term, [180, poleLat], [-180, poleLat], term[0]]];
}

function statusColor(status: string): [number,number,number,number] {
  if (status === 'CRITICAL')   return [239, 68, 68, 255];
  if (status === 'WARNING')    return [245,158, 11, 255];
  if (status === 'MANEUVERING')return [99, 102,241, 255];
  return [16, 185, 129, 255];
}

function DeckOverlay({ layers }: { layers: any[] }) {
  const overlay = useControl<MapboxOverlay>(
    () => new MapboxOverlay({ layers }),
    { position: 'top-left' }
  );
  overlay.setProps({ layers });
  return null;
}

export default function GroundTrackMap({ snapshot, selectedSatId, onSelectSat }: Props) {
  // History ring buffer: satId → [[lon, lat], ...]
  const historyRef    = useRef<Record<string, [number,number][]>>({});
  const lastSampleRef = useRef<number>(0);

  // Predicted tracks from backend
  const [predictedTracks, setPredictedTracks] = useState<
    { id: string; status: string; predicted: [number,number][][] }[]
  >([]);

  // Sample history every 30s from incoming snapshot
  useEffect(() => {
    if (!snapshot?.satellites.length) return;
    const now = Date.now();
    if (now - lastSampleRef.current < HISTORY_INTERVAL_MS) return;
    lastSampleRef.current = now;

    const h = historyRef.current;
    for (const sat of snapshot.satellites) {
      const trail = h[sat.id] ?? [];
      trail.push([sat.lon, sat.lat]);
      if (trail.length > HISTORY_MAX) trail.shift();
      h[sat.id] = trail;
    }
  }, [snapshot]);

  // Fetch predicted tracks from backend every 60s
  useEffect(() => {
    const fetchTracks = async () => {
      try {
        const res = await fetch('/api/visualization/tracks');
        if (!res.ok) return;
        const data = await res.json();
        setPredictedTracks(data.tracks ?? []);
      } catch { /* backend not ready */ }
    };
    fetchTracks();
    const id = setInterval(fetchTracks, TRACKS_INTERVAL_MS);
    return () => clearInterval(id);
  }, []);

  const layers = useMemo(() => {
    const nightPolygons = buildNightPolygon(new Date());
    const h = historyRef.current;

    // Build history trail path data (split at antimeridian)
    const historyPaths: { path: [number,number][]; color: [number,number,number,number] }[] = [];
    for (const sat of snapshot?.satellites ?? []) {
      const trail = h[sat.id];
      if (!trail || trail.length < 2) continue;
      // Split at antimeridian
      let cur: [number,number][] = [trail[0]];
      for (let i = 1; i < trail.length; i++) {
        if (Math.abs(trail[i][0] - trail[i-1][0]) > 180) {
          if (cur.length >= 2) historyPaths.push({ path: cur, color: statusColor(sat.status) });
          cur = [trail[i]];
        } else {
          cur.push(trail[i]);
        }
      }
      if (cur.length >= 2) historyPaths.push({ path: cur, color: statusColor(sat.status) });
    }

    // Build predicted path data — use fixed bright color per status for visibility
    const trackColor = (status: string): [number,number,number,number] => {
      if (status === 'CRITICAL')    return [255, 100, 100, 220];
      if (status === 'WARNING')     return [255, 200,  60, 220];
      if (status === 'MANEUVERING') return [160, 160, 255, 220];
      return [100, 220, 180, 200]; // NOMINAL — teal
    };
    const predictedPaths: { path: [number,number][]; color: [number,number,number,number] }[] = [];
    for (const track of predictedTracks) {
      const c = trackColor(track.status);
      for (const seg of track.predicted) {
        if (seg.length >= 2) {
          predictedPaths.push({ path: seg as [number,number][], color: c });
        }
      }
    }

    return [
      // Night shadow
      new SolidPolygonLayer({
        id: 'terminator-layer',
        data: [{ contour: nightPolygons }],
        getPolygon: (d: any) => d.contour,
        getFillColor: [0, 5, 20, 110],
        filled: true,
      }),

      // History trail (solid, fading)
      new PathLayer({
        id: 'history-trail-layer',
        data: historyPaths,
        getPath: (d: any) => d.path,
        getColor: (d: any) => d.color,
        getWidth: 1.5,
        widthMinPixels: 1,
        widthMaxPixels: 3,
        opacity: 0.6,
        pickable: false,
      }),

      // Predicted track (dashed) — highPrecisionDash needed for deck.gl 9.x
      new PathLayer({
        id: 'predicted-track-layer',
        data: predictedPaths,
        getPath: (d: any) => d.path,
        getColor: (d: any) => d.color,
        getWidth: 2,
        widthMinPixels: 1.5,
        widthMaxPixels: 3,
        getDashArray: [8, 5],
        dashJustified: true,
        extensions: [new PathStyleExtension({ dash: true, highPrecisionDash: true })],
        pickable: false,
      }),

      // Debris density heatmap (visible at low zoom for situational awareness)
      new HeatmapLayer({
        id: 'debris-heatmap-layer',
        data: snapshot?.debris_cloud ?? [],
        getPosition: (d: any) => [d[2], d[1]],
        getWeight: 1,
        radiusPixels: 30,
        intensity: 1.5,
        threshold: 0.05,
        colorRange: [
          [0, 0, 0, 0],
          [255, 140, 0, 80],
          [255, 80, 0, 140],
          [255, 40, 40, 200],
          [255, 0, 0, 255],
        ],
        pickable: false,
      }),

      // Debris scatter (individual dots at higher zoom)
      new ScatterplotLayer({
        id: 'debris-layer',
        data: snapshot?.debris_cloud ?? [],
        getPosition: (d: any) => [d[2], d[1]],
        getFillColor: [255, 60, 60, 200],
        getRadius: 30000,
        radiusMinPixels: 1.5,
        radiusMaxPixels: 4,
        pickable: false,
      }),

      // Selected satellite halo
      new ScatterplotLayer({
        id: 'satellite-halo-layer',
        data: snapshot?.satellites.filter(s => s.id === selectedSatId) ?? [],
        getPosition: (d: any) => [d.lon, d.lat],
        getFillColor: [0, 0, 0, 0],
        getLineColor: [255, 255, 255, 200],
        getRadius: 160000,
        radiusMinPixels: 14,
        radiusMaxPixels: 22,
        stroked: true,
        filled: false,
        lineWidthMinPixels: 2,
        pickable: false,
      }),

      // Satellites
      new ScatterplotLayer({
        id: 'satellite-layer',
        data: snapshot?.satellites ?? [],
        getPosition: (d: any) => [d.lon, d.lat],
        getFillColor: (d: any) =>
          d.id === selectedSatId ? [255, 255, 255, 255] : statusColor(d.status),
        getRadius: (d: any) => d.id === selectedSatId ? 120000 : 80000,
        radiusMinPixels: 5,
        radiusMaxPixels: 14,
        pickable: true,
        onClick: (info: any) => {
          if (info.object) onSelectSat(info.object.id === selectedSatId ? null : info.object.id);
        },
        updateTriggers: { getFillColor: selectedSatId, getRadius: selectedSatId },
      }),
    ];
  }, [snapshot, selectedSatId, predictedTracks]);

  const hasData = (snapshot?.satellites.length ?? 0) + (snapshot?.debris_cloud.length ?? 0) > 0;

  return (
    <div className="absolute inset-0 w-full h-full" style={{ cursor: 'pointer' }}>
      <Map
        initialViewState={INITIAL_VIEW_STATE}
        mapStyle={MAP_STYLE}
        attributionControl={false}
        renderWorldCopies={false}
        style={{ width: '100%', height: '100%' }}
      >
        <DeckOverlay layers={layers} />
      </Map>

      {!hasData && (
        <div className="absolute inset-0 flex items-center justify-center pointer-events-none z-10">
          <div className="bg-[#0a0f18]/90 border border-[var(--color-orbit-border)] px-6 py-3 flex items-center gap-3">
            <span className="w-2 h-2 bg-[var(--color-warning)] rounded-full animate-pulse" />
            <span className="text-[11px] font-mono text-[var(--color-text-muted)] tracking-widest">
              AWAITING TELEMETRY FEED — run data/live_feed.py
            </span>
          </div>
        </div>
      )}
    </div>
  );
}
