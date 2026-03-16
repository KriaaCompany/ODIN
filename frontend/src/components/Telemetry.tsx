import { useState, useEffect } from 'react';
import { AreaChart, Area, XAxis, YAxis, CartesianGrid, Tooltip, ResponsiveContainer } from 'recharts';
import { MockDataService } from '../api/mockData';
import type { TelemetryData } from '../api/mockData';

export default function Telemetry() {
  const [perfData, setPerfData] = useState<TelemetryData[]>([]);
  const fleetFuelAvg = 85; 

  useEffect(() => {
    let mounted = true;
    MockDataService.getTelemetry().then(res => {
        if (mounted) setPerfData(res);
    });
    return () => { mounted = false; };
  }, []);

  return (
    <div className="w-full h-full flex flex-col gap-4 p-2 overflow-y-auto custom-scrollbar">
        {/* Fleet Fuel Gauge */}
        <div className="bg-black border border-neutral-800/50 rounded-xl p-4 shadow-inner">
            <h3 className="text-xs uppercase text-slate-400 mb-2 font-semibold">Fleet Fuel Reserve</h3>
            
            <div className="flex items-center gap-4">
                <div className="relative w-16 h-16 flex items-center justify-center shrink-0">
                    <svg className="w-16 h-16 transform -rotate-90">
                        <circle cx="32" cy="32" r="28" stroke="currentColor" strokeWidth="6" fill="transparent" className="text-slate-800" />
                        <circle cx="32" cy="32" r="28" stroke="currentColor" strokeWidth="6" fill="transparent" 
                            strokeDasharray={`${fleetFuelAvg * 1.75} 175`} 
                            className="text-emerald-500 transition-all duration-1000" />
                    </svg>
                    <span className="absolute text-sm font-bold text-slate-200">{fleetFuelAvg}%</span>
                </div>
                <div className="flex-1">
                    <div className="flex justify-between text-xs mb-2">
                        <span className="text-neutral-500 uppercase font-semibold">Total Mass</span>
                        <span className="font-mono text-neutral-300">2,425.2 <span className="text-neutral-600">kg</span></span>
                    </div>
                     <div className="flex justify-between text-xs mb-1">
                        <span className="text-neutral-500 uppercase font-semibold">Active Burn</span>
                        <span className="font-mono text-amber-500">12.5 <span className="text-amber-500/50">kg/h</span></span>
                    </div>
                </div>
            </div>
        </div>

        {/* Efficiency Chart */}
        <div className="flex-1 flex flex-col min-h-[150px]">
             <h3 className="text-xs uppercase text-neutral-500 mb-2 font-semibold">dV Cost vs Avoidance (24h)</h3>
             <div className="flex-1 w-full relative bg-black rounded-xl border border-neutral-800/50 p-3 shadow-inner">
                <div className="absolute inset-x-3 inset-y-3">
                  <ResponsiveContainer width="100%" height="100%">
                      <AreaChart data={perfData} margin={{ top: 5, right: 0, left: -20, bottom: 0 }}>
                        <defs>
                            <linearGradient id="colorFuel" x1="0" y1="0" x2="0" y2="1">
                                <stop offset="5%" stopColor="#f97316" stopOpacity={0.3}/>
                                <stop offset="95%" stopColor="#f97316" stopOpacity={0}/>
                            </linearGradient>
                            <linearGradient id="colorCollisions" x1="0" y1="0" x2="0" y2="1">
                                <stop offset="5%" stopColor="#10b981" stopOpacity={0.3}/>
                                <stop offset="95%" stopColor="#10b981" stopOpacity={0}/>
                            </linearGradient>
                        </defs>
                        <XAxis dataKey="time" tick={{ fontSize: 10, fill: '#525252' }} tickLine={false} axisLine={false} />
                        <YAxis tick={{ fontSize: 10, fill: '#525252' }} tickLine={false} axisLine={false} />
                        <CartesianGrid strokeDasharray="3 3" stroke="#262626" vertical={false} />
                        <Tooltip 
                            contentStyle={{ backgroundColor: '#000000', borderColor: '#262626', borderRadius: '8px', fontSize: '12px' }}
                            itemStyle={{ color: '#d4d4d4' }}
                        />
                        <Area type="monotone" dataKey="collisions" stroke="#10b981" strokeWidth={2} fillOpacity={1} fill="url(#colorCollisions)" name="Avoided" />
                        <Area type="monotone" dataKey="fuel" stroke="#f97316" strokeWidth={2} fillOpacity={1} fill="url(#colorFuel)" name="Fuel (kg)" />
                    </AreaChart>
                  </ResponsiveContainer>
                </div>
             </div>
        </div>
    </div>
  );
}
