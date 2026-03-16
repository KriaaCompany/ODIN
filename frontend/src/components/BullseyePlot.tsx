import { useState, useEffect } from 'react';
import { PolarAngleAxis, PolarGrid, PolarRadiusAxis, Scatter, ScatterChart, Tooltip, ResponsiveContainer } from 'recharts';
import { MockDataService } from '../api/mockData';
import type { ConjunctionEvent } from '../api/mockData';

const CustomTooltip = ({ active, payload }: any) => {
  if (active && payload && payload.length) {
    const data = payload[0].payload;
    return (
      <div className="bg-black border border-neutral-800 p-3 rounded-lg shadow-2xl backdrop-blur-md">
        <p className="font-bold text-neutral-200 mb-1">{data.id}</p>
        <div className="grid grid-cols-2 gap-x-4 gap-y-1 text-sm">
          <span className="text-neutral-500">TCA:</span>
          <span className="text-neutral-200 font-mono">{data.tca.toFixed(1)}m</span>
          <span className="text-neutral-500">Miss Dist:</span>
          <span className="text-neutral-200 font-mono">{data.missDistance.toFixed(2)}km</span>
          <span className="text-neutral-500">Angle:</span>
          <span className="text-neutral-200 font-mono">{data.angle.toFixed(1)}°</span>
        </div>
      </div>
    );
  }
  return null;
};

export default function BullseyePlot() {
  const [data, setData] = useState<ConjunctionEvent[]>([]);

  useEffect(() => {
    let mounted = true;
    const fetchConjunctions = async () => {
      const res = await MockDataService.getConjunctions();
      if (mounted) setData(res);
    };

    fetchConjunctions();
    const interval = setInterval(fetchConjunctions, 1000);
    return () => {
        mounted = false;
        clearInterval(interval);
    };
  }, []);

  return (
    <div className="w-full h-full p-2 relative">
       {/* Decorator rings */}
       <div className="absolute inset-0 pointer-events-none flex items-center justify-center">
            <div className="w-[80%] h-[80%] rounded-full border border-rose-500/20 shadow-[0_0_15px_rgba(225,29,72,0.1)] absolute" />
            <div className="w-[50%] h-[50%] rounded-full border border-rose-500/30 shadow-[0_0_20px_rgba(225,29,72,0.2)] absolute" />
            <div className="w-[20%] h-[20%] rounded-full border-2 border-rose-500/50 shadow-[0_0_30px_rgba(225,29,72,0.4)] bg-rose-500/10 absolute flex items-center justify-center">
                <div className="w-1.5 h-1.5 bg-neutral-400 rounded-full animate-pulse shadow-[0_0_10px_rgba(163,163,163,1)]" />
            </div>
       </div>

      <ResponsiveContainer width="100%" height="100%">
        <ScatterChart>
          <PolarGrid stroke="#334155" strokeDasharray="3 3" />
          <PolarAngleAxis dataKey="angle" type="number" domain={[0, 360]} angleAxisId={0} tick={false} axisLine={false} />
          <PolarRadiusAxis angle={90} domain={[0, 100]} tick={false} axisLine={false} />
          
          <Tooltip content={<CustomTooltip />} cursor={{ strokeDasharray: '3 3', stroke: '#cbd5e1' }} />
          
          <Scatter name="Debris" data={data} fill="#8884d8">
            {
                // We use custom cell to apply mapped colors, but recharts scatter supports dynamic fill on data
            }
          </Scatter>
        </ScatterChart>
      </ResponsiveContainer>
    </div>
  );
}
