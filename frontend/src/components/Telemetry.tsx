import { useState, useEffect } from 'react';
import { AreaChart, Area, XAxis, YAxis, CartesianGrid, ResponsiveContainer } from 'recharts';
import { DataService } from '../api/client';
import type { TelemetryData, SnapshotResponse } from '../api/client';

interface Props {
  snapshot: SnapshotResponse | null;
  selectedSatId: string | null;
}

export default function Telemetry({ snapshot, selectedSatId }: Props) {
  const [perfData, setPerfData] = useState<TelemetryData[]>([]);
  const [hovered, setHovered] = useState<any>(null);

  useEffect(() => {
    let mounted = true;
    DataService.getTelemetry().then(res => {
      if (mounted) setPerfData(res);
    });
    return () => { mounted = false; };
  }, []);

  const sat = snapshot?.satellites.find(s => s.id === selectedSatId) ?? null;
  const allSats = snapshot?.satellites ?? [];
  const fuelAvgPct = allSats.length
    ? Math.round(allSats.reduce((sum, s) => sum + s.fuel_kg, 0) / allSats.length / 50 * 100)
    : 0;
  const displayFuelPct = sat ? Math.round(sat.fuel_kg / 50 * 100) : fuelAvgPct;
  const displayFuelKg = sat ? sat.fuel_kg : allSats.reduce((s, x) => s + x.fuel_kg, 0);
  const displayLabel = sat ? sat.id : 'Fleet Average';

  return (
    <div className="w-full h-full flex flex-col gap-4 p-2 overflow-y-auto custom-scrollbar">
      {/* Fuel — per-satellite bars if fleet, single gauge if selected */}
      <div className="bg-black border border-neutral-800/50 rounded-xl p-4 shadow-inner">
        <h3 className="text-xs uppercase text-slate-400 mb-3 font-semibold">
          {sat ? 'Satellite Fuel' : 'Fleet Fuel Heatmap'}
        </h3>

        {sat ? (
          /* Single satellite gauge */
          <div className="flex items-center gap-4">
            <div className="relative w-16 h-16 flex items-center justify-center shrink-0">
              <svg className="w-16 h-16 transform -rotate-90">
                <circle cx="32" cy="32" r="28" stroke="currentColor" strokeWidth="6" fill="transparent" className="text-slate-800" />
                <circle cx="32" cy="32" r="28" stroke="currentColor" strokeWidth="6" fill="transparent"
                  strokeDasharray={`${displayFuelPct * 1.75} 175`}
                  className={`transition-all duration-1000 ${displayFuelPct < 20 ? 'text-red-500' : displayFuelPct < 50 ? 'text-amber-500' : 'text-emerald-500'}`}
                />
              </svg>
              <span className="absolute text-sm font-bold text-slate-200">{displayFuelPct}%</span>
            </div>
            <div className="flex-1 min-w-0">
              <p className="text-[10px] text-neutral-500 font-mono truncate mb-2">{displayLabel}</p>
              <div className="flex justify-between text-xs mb-1">
                <span className="text-neutral-500 uppercase font-semibold">Fuel</span>
                <span className="font-mono text-neutral-300">{displayFuelKg.toFixed(1)} <span className="text-neutral-600">kg</span></span>
              </div>
              <div className="flex justify-between text-xs">
                <span className="text-neutral-500 uppercase font-semibold">Status</span>
                <span className={`font-mono font-bold ${sat.status === 'CRITICAL' ? 'text-red-400' : sat.status === 'WARNING' ? 'text-amber-400' : 'text-emerald-400'}`}>
                  {sat.status}
                </span>
              </div>
            </div>
          </div>
        ) : (
          /* Fleet heatmap — horizontal bar per satellite */
          <div className="space-y-1.5 max-h-32 overflow-y-auto custom-scrollbar">
            {allSats.length === 0 && (
              <p className="text-[10px] text-neutral-600 font-mono">Awaiting feed...</p>
            )}
            {allSats.map(s => {
              const pct = Math.round(s.fuel_kg / 50 * 100);
              const color = pct < 20 ? '#ef4444' : pct < 50 ? '#f59e0b' : '#10b981';
              return (
                <div key={s.id} className="flex items-center gap-2">
                  <span className="text-[9px] font-mono text-neutral-500 w-28 shrink-0 truncate">{s.id.split('-').slice(-2).join('-')}</span>
                  <div className="flex-1 h-2 bg-neutral-800 rounded-full overflow-hidden">
                    <div className="h-full rounded-full transition-all duration-500" style={{ width: `${pct}%`, backgroundColor: color }} />
                  </div>
                  <span className="text-[9px] font-mono text-neutral-500 w-8 text-right shrink-0">{pct}%</span>
                </div>
              );
            })}
          </div>
        )}
      </div>

      {/* dV Chart */}
      <div className="flex-1 flex flex-col min-h-[150px]">
        <h3 className="text-xs uppercase text-neutral-500 mb-2 font-semibold">dV Cost vs Avoidance (24h)</h3>
        <div className="flex-1 w-full relative bg-black rounded-xl border border-neutral-800/50 p-3 shadow-inner">
          <div className="absolute inset-x-3 inset-y-3">
            <ResponsiveContainer width="100%" height="100%">
              <AreaChart data={perfData} margin={{ top: 5, right: 0, left: -20, bottom: 0 }}
                onMouseMove={(s: any) => {
                  if (s?.activePayload) setHovered(s.activePayload.reduce((a: any, p: any) => ({ ...a, [p.dataKey]: p.value, time: s.activeLabel }), {}));
                }}
                onMouseLeave={() => setHovered(null)}
              >
                <defs>
                  <linearGradient id="colorFuel" x1="0" y1="0" x2="0" y2="1">
                    <stop offset="5%" stopColor="#f97316" stopOpacity={0.3} />
                    <stop offset="95%" stopColor="#f97316" stopOpacity={0} />
                  </linearGradient>
                  <linearGradient id="colorCollisions" x1="0" y1="0" x2="0" y2="1">
                    <stop offset="5%" stopColor="#10b981" stopOpacity={0.3} />
                    <stop offset="95%" stopColor="#10b981" stopOpacity={0} />
                  </linearGradient>
                </defs>
                <XAxis dataKey="time" tick={{ fontSize: 10, fill: '#525252' }} tickLine={false} axisLine={false} />
                <YAxis tick={{ fontSize: 10, fill: '#525252' }} tickLine={false} axisLine={false} />
                <CartesianGrid strokeDasharray="3 3" stroke="#262626" vertical={false} />
                <Area type="monotone" dataKey="avoidances" stroke="#10b981" strokeWidth={2} fillOpacity={1} fill="url(#colorCollisions)" name="Avoided" />
                <Area type="monotone" dataKey="fuel" stroke="#f97316" strokeWidth={2} fillOpacity={1} fill="url(#colorFuel)" name="Fuel (kg)" />
              </AreaChart>
            </ResponsiveContainer>
          </div>
        </div>

        {/* Stats pane below chart */}
        <div className="mt-2 grid grid-cols-2 gap-2">
          <div className="bg-black border border-neutral-800/50 rounded px-3 py-1.5 flex items-center justify-between">
            <span className="flex items-center gap-1.5 text-[10px] text-neutral-500 uppercase font-semibold">
              <span className="w-2 h-2 rounded-full bg-emerald-500 inline-block" />
              Avoided
            </span>
            <span className="font-mono text-xs text-neutral-200">
              {hovered ? hovered.avoidances?.toFixed(1) ?? '—' : (perfData.at(-1)?.avoidances?.toFixed(1) ?? '—')}
            </span>
          </div>
          <div className="bg-black border border-neutral-800/50 rounded px-3 py-1.5 flex items-center justify-between">
            <span className="flex items-center gap-1.5 text-[10px] text-neutral-500 uppercase font-semibold">
              <span className="w-2 h-2 rounded-full bg-orange-500 inline-block" />
              Fuel kg
            </span>
            <span className="font-mono text-xs text-neutral-200">
              {hovered ? hovered.fuel?.toFixed(2) ?? '—' : (perfData.at(-1)?.fuel?.toFixed(2) ?? '—')}
            </span>
          </div>
        </div>
      </div>
    </div>
  );
}
