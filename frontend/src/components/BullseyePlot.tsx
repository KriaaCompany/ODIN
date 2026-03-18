import { useState, useEffect } from 'react';
import { ScatterChart, Scatter, PolarGrid, PolarAngleAxis, PolarRadiusAxis, Tooltip, ResponsiveContainer } from 'recharts';

interface CDM {
  sat_id: string;
  deb_id: string;
  tca_minutes: number;
  miss_dist_km: number;
  rel_x: number; rel_y: number; rel_z: number;
  critical: boolean;
}

interface PlotPoint {
  id: string;
  tca: number;      // radial = TCA in minutes
  angle: number;    // approach angle degrees
  miss: number;     // km
  fill: string;
  size: number;
}

const CustomTooltip = ({ active, payload }: any) => {
  if (!active || !payload?.length) return null;
  const d = payload[0].payload;
  return (
    <div className="bg-black border border-neutral-800 p-3 shadow-2xl text-xs">
      <p className="font-bold text-neutral-200 mb-1">{d.id}</p>
      <p className="text-neutral-400">TCA: <span className="text-neutral-200 font-mono">{d.tca.toFixed(1)} min</span></p>
      <p className="text-neutral-400">Miss: <span className={`font-mono font-bold ${d.miss < 1 ? 'text-red-400' : d.miss < 5 ? 'text-amber-400' : 'text-emerald-400'}`}>{d.miss.toFixed(3)} km</span></p>
    </div>
  );
};

export default function BullseyePlot({ selectedSatId }: { selectedSatId: string | null }) {
  const [cdms, setCdms] = useState<CDM[]>([]);
  const [useMock, setUseMock] = useState(false);

  useEffect(() => {
    let mounted = true;
    const fetchCdms = async () => {
      try {
        const res = await fetch('/api/visualization/cdms');
        if (!res.ok) throw new Error();
        const data = await res.json();
        if (mounted) {
          const list: CDM[] = data.cdms ?? [];
          if (list.length === 0) setUseMock(true);
          else { setCdms(list); setUseMock(false); }
        }
      } catch {
        if (mounted) setUseMock(true);
      }
    };
    fetchCdms();
    const id = setInterval(fetchCdms, 3000);
    return () => { mounted = false; clearInterval(id); };
  }, []);

  // Filter to selected satellite if one is chosen
  const filtered = selectedSatId
    ? cdms.filter(c => c.sat_id === selectedSatId)
    : cdms;

  // Convert CDMs to polar plot points
  const points: PlotPoint[] = (useMock ? MOCK_POINTS : filtered.map(c => {
    const angle = Math.atan2(c.rel_y, c.rel_x) * 180 / Math.PI;
    const fill  = c.miss_dist_km < 1 ? '#ef4444' : c.miss_dist_km < 5 ? '#f59e0b' : '#10b981';
    return {
      id:    c.deb_id,
      tca:   Math.max(0, c.tca_minutes),
      angle: ((angle % 360) + 360) % 360,
      miss:  c.miss_dist_km,
      fill,
      size:  Math.max(8, 60 - c.miss_dist_km * 4),
    };
  }));

  return (
    <div className="w-full h-full p-2 relative">
      <div className="absolute inset-0 pointer-events-none flex items-center justify-center">
        <div className="w-[80%] h-[80%] rounded-full border border-rose-500/20 absolute" />
        <div className="w-[50%] h-[50%] rounded-full border border-rose-500/30 absolute" />
        <div className="w-[20%] h-[20%] rounded-full border-2 border-rose-500/50 bg-rose-500/10 absolute flex items-center justify-center">
          <div className="w-1.5 h-1.5 bg-neutral-400 rounded-full animate-pulse" />
        </div>
      </div>

      {points.length === 0 && !useMock && (
        <div className="absolute inset-0 flex items-center justify-center">
          <p className="text-[10px] font-mono text-neutral-600">NO ACTIVE CONJUNCTIONS</p>
        </div>
      )}

      <ResponsiveContainer width="100%" height="100%">
        <ScatterChart>
          <PolarGrid stroke="#334155" strokeDasharray="3 3" />
          <PolarAngleAxis dataKey="angle" type="number" domain={[0, 360]} angleAxisId={0} tick={false} axisLine={false} />
          <PolarRadiusAxis angle={90} domain={[0, 120]} tick={false} axisLine={false} />
          <Tooltip content={<CustomTooltip />} cursor={{ strokeDasharray: '3 3', stroke: '#cbd5e1' }} />
          <Scatter
            name="Debris"
            data={points}
            fill="#8884d8"
            shape={(props: any) => {
              const { cx, cy, payload } = props;
              return <circle cx={cx} cy={cy} r={Math.sqrt(payload.size)} fill={payload.fill} fillOpacity={0.85} />;
            }}
          />
        </ScatterChart>
      </ResponsiveContainer>

      <div className="absolute bottom-2 left-2 flex gap-3 text-[9px] font-mono">
        <span className="flex items-center gap-1"><span className="w-2 h-2 rounded-full bg-emerald-500 inline-block"/>Safe (&gt;5km)</span>
        <span className="flex items-center gap-1"><span className="w-2 h-2 rounded-full bg-amber-500 inline-block"/>&lt;5km</span>
        <span className="flex items-center gap-1"><span className="w-2 h-2 rounded-full bg-red-500 inline-block"/>Critical &lt;1km</span>
      </div>
    </div>
  );
}

// Mock data for when CDMs are empty (demo fallback)
const MOCK_POINTS: PlotPoint[] = [
  { id:'DEB-A', tca:45, angle:30,  miss:8.2,  fill:'#10b981', size:20 },
  { id:'DEB-B', tca:22, angle:135, miss:3.4,  fill:'#f59e0b', size:35 },
  { id:'DEB-C', tca:8,  angle:270, miss:0.6,  fill:'#ef4444', size:55 },
  { id:'DEB-D', tca:60, angle:200, miss:12.0, fill:'#10b981', size:15 },
  { id:'DEB-E', tca:15, angle:80,  miss:4.1,  fill:'#f59e0b', size:30 },
];
