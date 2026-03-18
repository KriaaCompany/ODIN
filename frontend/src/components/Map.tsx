import { useEffect, useState, useMemo } from 'react';
import DeckGL from '@deck.gl/react';
import { ScatterplotLayer, SolidPolygonLayer } from '@deck.gl/layers';
import MapGL from 'react-map-gl/maplibre';
import 'maplibre-gl/dist/maplibre-gl.css';
import { DataService } from '../api/client';
import type { SnapshotResponse } from '../api/client';

const INITIAL_VIEW_STATE = {
  longitude: 0,
  latitude: 20,
  zoom: 1.5,
  pitch: 0,
  bearing: 0,
};

const MAP_STYLE = 'https://basemaps.cartocdn.com/gl/dark-matter-nolabels-gl-style/style.json';

// ---------------------------------------------------------------------------
// Correct terminator polygon
// Subsolar point: latitude = solar declination, longitude = solar noon meridian
// Terminator condition: sin(lat)*sin(D) + cos(lat)*cos(D)*cos(lon - sunLon) = 0
//   => lat = atan(-cos(lon - sunLon) / tan(D))
// ---------------------------------------------------------------------------
function buildNightPolygon(date: Date): [number, number][] {
  const DEG = Math.PI / 180;
  const RAD = 180 / Math.PI;

  // Solar declination (approx, degrees)
  const start = Date.UTC(date.getUTCFullYear(), 0, 0);
  const doy = Math.floor((date.getTime() - start) / 86_400_000);
  const decl = -23.45 * Math.cos(DEG * (360 / 365) * (doy + 10));

  // Subsolar longitude: solar noon moves 15°/hour; at UTC 12:00 it is at lon=0
  const utcH = date.getUTCHours() + date.getUTCMinutes() / 60 + date.getUTCSeconds() / 3600;
  const sunLon = (12 - utcH) * 15; // degrees

  const declRad = decl * DEG;

  // Guard against near-zero declination (equinox) where tan(decl) → 0
  if (Math.abs(decl) < 0.5) {
    // At equinox the terminator is the two meridians ±90° from the noon meridian
    const nightLon = ((sunLon + 180) % 360 + 360) % 360 - 180;
    return [
      [nightLon - 90, 90], [nightLon + 90, 90],
      [nightLon + 90, -90], [nightLon - 90, -90],
    ];
  }

  // Trace the terminator from lon -180 to +180
  const pts: [number, number][] = [];
  for (let lon = -180; lon <= 180; lon += 2) {
    const lonOffset = (lon - sunLon) * DEG;
    const latRad = Math.atan(-Math.cos(lonOffset) / Math.tan(declRad));
    pts.push([lon, latRad * RAD]);
  }

  // Close via the pole that is in darkness:
  // If sun is north (decl > 0), the south pole is in darkness → close at -90
  // If sun is south (decl < 0), the north pole is in darkness → close at +90
  const poleLat = decl > 0 ? -90 : 90;
  pts.push([180, poleLat]);
  pts.push([-180, poleLat]);

  return pts;
}

export default function GroundTrackMap() {
  const [data, setData] = useState<SnapshotResponse | null>(null);

  useEffect(() => {
    let mounted = true;
    const fetchData = async () => {
      const res = await DataService.getSnapshot();
      if (mounted) setData(res);
    };

    fetchData();
    const id = setInterval(fetchData, 2000);
    return () => { mounted = false; clearInterval(id); };
  }, []);

  const [hoverInfo, setHoverInfo] = useState<any>(null);

  const layers = useMemo(() => {
    const nightPolygon = buildNightPolygon(new Date());

    return [
      // Night shadow — correct terminator
      new SolidPolygonLayer({
        id: 'terminator-layer',
        data: [{ contour: nightPolygon }],
        getPolygon: (d: any) => d.contour,
        getFillColor: [0, 5, 20, 120],
      }),

      // Debris cloud — [id, lat, lon, alt]
      new ScatterplotLayer({
        id: 'debris-layer',
        data: data?.debris_cloud ?? [],
        getPosition: (d: any) => [d[2], d[1]],
        getFillColor: [255, 60, 60, 200],
        getRadius: 30000,
        radiusMinPixels: 1.5,
        radiusMaxPixels: 4,
        pickable: false,
      }),

      // Active satellites
      new ScatterplotLayer({
        id: 'satellite-layer',
        data: data?.satellites ?? [],
        getPosition: (d: any) => [d.lon, d.lat],
        getFillColor: (d: any) =>
          d.status === 'CRITICAL' ? [239, 68, 68, 255] :
          d.status === 'WARNING'  ? [245, 158, 11, 255] :
                                    [16, 185, 129, 255],
        getRadius: 80000,
        radiusMinPixels: 5,
        radiusMaxPixels: 10,
        pickable: true,
        onHover: (info: any) => setHoverInfo(info.object ? info : null),
      }),
    ];
  }, [data]);

  const [viewState, setViewState] = useState({
    ...INITIAL_VIEW_STATE,
    minZoom: 1.5,
    maxZoom: 10,
  });

  const handleViewStateChange = ({ viewState: vs }: any) => {
    setViewState({
      ...vs,
      longitude: Math.max(-180, Math.min(180, vs.longitude)),
      latitude: Math.max(-85, Math.min(85, vs.latitude)),
    } as any);
  };

  return (
    <div
      className="absolute inset-0 w-full h-full bg-[var(--color-orbit-dark)] z-0 touch-none"
      onWheel={(e) => e.stopPropagation()}
    >
      <DeckGL
        viewState={viewState}
        onViewStateChange={handleViewStateChange}
        controller={{ dragRotate: false, scrollZoom: true, keyboard: false, dragPan: true }}
        layers={layers}
        getCursor={({ isHovering }: any) => isHovering ? 'pointer' : 'crosshair'}
      >
        <MapGL {...viewState} mapStyle={MAP_STYLE} reuseMaps renderWorldCopies={false} />

        {hoverInfo?.object && (
          <div
            className="absolute z-50 bg-[#0d121c]/95 backdrop-blur-md border border-[#1e293b] p-3 rounded shadow-[0_0_15px_rgba(0,0,0,0.8)] pointer-events-none -translate-x-1/2 min-w-[200px]"
            style={{ left: hoverInfo.x, top: hoverInfo.y - 10, transform: 'translate(-50%, -100%)' }}
          >
            <div className="text-[#10b981] font-mono font-bold text-sm mb-2 border-b border-[#1e293b] pb-1.5 flex justify-between items-center">
              <span>{hoverInfo.object.id}</span>
              <span className="text-[10px] bg-[#10b981]/10 px-1.5 py-0.5 text-[#10b981]">OPRV</span>
            </div>
            <div className="text-xs text-[#e2e8f0] grid grid-cols-[60px_1fr] gap-x-2 gap-y-1.5">
              <span className="text-[#64748b]">STATUS</span>
              <span className="font-mono text-[#10b981]">{hoverInfo.object.status}</span>
              <span className="text-[#64748b]">FUEL</span>
              <span className="font-mono">{hoverInfo.object.fuel_kg.toFixed(2)} kg</span>
              <span className="text-[#64748b]">LAT</span>
              <span className="font-mono">{hoverInfo.object.lat.toFixed(4)}°</span>
              <span className="text-[#64748b]">LON</span>
              <span className="font-mono">{hoverInfo.object.lon.toFixed(4)}°</span>
            </div>
          </div>
        )}
      </DeckGL>
    </div>
  );
}
