import { useEffect, useState, useMemo } from 'react';
import DeckGL from '@deck.gl/react';
import { ScatterplotLayer, SolidPolygonLayer, PathLayer } from '@deck.gl/layers';
import { PathStyleExtension } from '@deck.gl/extensions';
import MapGL from 'react-map-gl/maplibre';
import 'maplibre-gl/dist/maplibre-gl.css';
import SunCalc from 'suncalc';
import { MockDataService } from '../api/mockData';
import type { SnapshotResponse } from '../api/mockData';

const INITIAL_VIEW_STATE = {
  longitude: 0,
  latitude: 20,
  zoom: 1.5,
  pitch: 0,
  bearing: 0
};

// Sleek dark matter map style for professional FDO dashboard look
const MAP_STYLE = 'https://basemaps.cartocdn.com/gl/dark-matter-nolabels-gl-style/style.json';

export default function GroundTrackMap() {
  const [data, setData] = useState<SnapshotResponse | null>(null);

  useEffect(() => {
    let mounted = true;
    const fetchData = async () => {
      const res = await MockDataService.getSnapshot();
      if (mounted) setData(res);
    };

    fetchData();
    const intervalId = setInterval(fetchData, 1000);

    return () => {
      mounted = false;
      clearInterval(intervalId);
    };
  }, []);

  const [hoverInfo, setHoverInfo] = useState<any>(null);

  const layers = useMemo(() => {
    if (!data) return [];

    // Calculate current sun position for Terminator line
    const now = new Date();
    const sunPos = SunCalc.getPosition(now, 0, 0);
    // Subsolar point (where sun is directly overhead)
    const dec = sunPos.altitude * (180 / Math.PI); 
    const gha = -sunPos.azimuth * (180 / Math.PI);
    
    // Generate night polygon (simplified, anti-solar hemisphere)
    const nightPolygon = [];
    for (let i = 0; i <= 360; i += 5) {
        const lon = gha + 180 + Math.cos(i * Math.PI / 180) * 90;
        const lat = -dec + Math.sin(i * Math.PI / 180) * 90;
        nightPolygon.push([
            ((lon + 180) % 360 + 360) % 360 - 180, // normalize lon
            Math.max(-90, Math.min(90, lat)) // clamp lat
        ]);
    }

    // Mock Trajectory generation for one selected satellite (SAT-Alpha-01)
    const selectedSat = data.satellites[0];
    const historicalPath = [];
    const predictedPath = [];
    
    // Generate an orbital ring track
    for (let i = -45; i <= 0; i++) {
        let lon = selectedSat.lon + (i * 0.1);
        if (lon < -180) lon += 360;
        historicalPath.push([lon, selectedSat.lat + Math.sin(i * 0.1) * 20]);
    }
    for (let i = 0; i <= 45; i++) {
        let lon = selectedSat.lon + (i * 0.1);
        if (lon > 180) lon -= 360;
        predictedPath.push([lon, selectedSat.lat + Math.sin(i * 0.1) * 20]);
    }

    return [
      // Terminator Line (Night Shadow)
      new SolidPolygonLayer({
        id: 'terminator-layer',
        data: [{ contour: nightPolygon }],
        getPolygon: (d: any) => d.contour,
        getFillColor: [0, 0, 0, 150], // Dark transparent overlay for night side
      }),
      // Historical Trajectory (Solid Line)
      new PathLayer({
        id: 'historical-path',
        data: [{ path: historicalPath }],
        getPath: (d: any) => d.path,
        getColor: [100, 200, 255, 200],
        getWidth: 3,
        widthMinPixels: 2
      }),
      // Predicted Trajectory (Dashed Line)
      new PathLayer({
        id: 'predicted-path',
        data: [{ path: predictedPath }],
        getPath: (d: any) => d.path,
        getColor: [255, 165, 0, 200], // Orange
        getWidth: 2,
        getDashArray: [4, 4],
        extensions: [new PathStyleExtension({dash: true})]
      }),
      // 10,000+ debris cloud
      new ScatterplotLayer({
        id: 'debris-layer',
        data: data.debris_cloud,
        getPosition: (d: any) => [d[2], d[1]], 
        getFillColor: [255, 50, 50, 180], // Red alert
        getRadius: 20000, 
        radiusMinPixels: 1.5,
        radiusMaxPixels: 4,
        pickable: false,
      }),
      // Active Satellites
      new ScatterplotLayer({
        id: 'satellite-layer',
        data: data.satellites,
        getPosition: (d: any) => [d.lon, d.lat], 
        getFillColor: [16, 185, 129, 255], // Emerald Green
        getRadius: 80000,
        radiusMinPixels: 4,
        radiusMaxPixels: 8,
        pickable: true,
        onHover: (info) => setHoverInfo(info.object ? info : null)
      }),
    ];
  }, [data]);

  const [viewState, setViewState] = useState({
    ...INITIAL_VIEW_STATE,
    minZoom: 1.5,
    maxZoom: 10,
  });

  const handleViewStateChange = ({ viewState: rawViewState }: any) => {
    // Restrict pan behavior to prevent infinite scrolling (NASA/ISRO dashboard style)
    const longitude = Math.max(-180, Math.min(180, rawViewState.longitude));
    const latitude = Math.max(-85, Math.min(85, rawViewState.latitude));
    
    setViewState({
      ...rawViewState,
      longitude,
      latitude,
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
        getCursor={({isHovering}) => isHovering ? 'pointer' : 'crosshair'}
      >
        <MapGL {...viewState} mapStyle={MAP_STYLE} reuseMaps renderWorldCopies={false} />
        
        {hoverInfo && hoverInfo.object && (
          <div 
            className="absolute z-50 bg-[#0d121c]/95 backdrop-blur-md border border-[#1e293b] p-3 rounded shadow-[0_0_15px_rgba(0,0,0,0.8)] pointer-events-none transform -translate-x-1/2 -translate-y-full mt-[-15px] min-w-[200px]"
            style={{ left: hoverInfo.x, top: hoverInfo.y }}
          >
            <div className="text-[#10b981] font-mono font-bold text-sm mb-2 border-b border-[#1e293b] pb-1.5 flex justify-between items-center">
              <span>{hoverInfo.object.id}</span>
              <span className="text-[10px] bg-[#10b981]/10 px-1.5 py-0.5 rounded text-[#10b981]">OPRV</span>
            </div>
            <div className="text-xs text-[#e2e8f0] grid grid-cols-[60px_1fr] gap-x-2 gap-y-1.5">
              <span className="text-[#64748b]">STATUS</span>
              <span className="font-mono text-[#10b981]">{hoverInfo.object.status}</span>
              <span className="text-[#64748b]">FUEL</span>
              <span className="font-mono text-[#e2e8f0]">{hoverInfo.object.fuel_kg.toFixed(2)} kg</span>
              <span className="text-[#64748b]">LAT</span>
              <span className="font-mono text-[#e2e8f0]">{hoverInfo.object.lat.toFixed(4)}°</span>
              <span className="text-[#64748b]">LON</span>
              <span className="font-mono text-[#e2e8f0]">{hoverInfo.object.lon.toFixed(4)}°</span>
            </div>
          </div>
        )}
      </DeckGL>
    </div>
  );
}
