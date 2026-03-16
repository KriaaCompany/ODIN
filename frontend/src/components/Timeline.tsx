import { useState, useEffect } from 'react';
import { Clock, Zap } from 'lucide-react';
import { MockDataService } from '../api/mockData';
import type { TimelineEvent } from '../api/mockData';

export default function Timeline() {
  const [events, setEvents] = useState<TimelineEvent[]>([]);
  const now = Date.now();
  const timelineStart = now - 30 * 60 * 1000; // 30 mins ago
  const timelineEnd = now + 60 * 60 * 1000;   // 60 mins ahead
  const totalDuration = timelineEnd - timelineStart;

  useEffect(() => {
    let mounted = true;
    MockDataService.getTimelineEvents().then(res => {
        if (mounted) setEvents(res);
    });
    return () => { mounted = false; };
  }, []);

  const getLeftPct = (time: number) => {
      return Math.max(0, Math.min(100, ((time - timelineStart) / totalDuration) * 100));
  }
  
  const getWidthPct = (time: number, durationSec: number) => {
      const startPct = ((time - timelineStart) / totalDuration) * 100;
      const endPct = (((time + durationSec * 1000) - timelineStart) / totalDuration) * 100;
      return Math.max(0.5, Math.min(100 - startPct, endPct - startPct)); // Min 0.5% width for visibility
  }

  return (
    <div className="w-full h-full flex items-center px-4 relative overflow-x-auto custom-scrollbar">
       <div className="min-w-[800px] w-full h-full relative">
           {/* Background Grid & Now Line */}
           <div className="absolute top-0 bottom-0 left-4 right-4 border-l border-r border-neutral-800/50 flex">
               {/* Tick marks every 15 mins */}
               {[0, 25, 50, 75, 100].map(pct => (
                   <div key={pct} className="absolute top-0 bottom-0 border-l border-neutral-800/50" style={{ left: `${pct}%`}}>
                       <div className="absolute -top-5 -translate-x-1/2 text-[10px] text-neutral-500 font-mono">
                            {pct === 33.3 ? 'NOW' : ''}
                       </div>
                   </div>
               ))}
               {/* Current Time Indicator */}
               <div className="absolute top-0 bottom-0 border-l-2 border-emerald-500/30 z-0" style={{ left: `${getLeftPct(now)}%` }}>
                   <div className="absolute -top-2 -translate-x-1/2 bg-emerald-500 w-2 h-2 rounded-full ring-2 ring-emerald-500/20" />
               </div>
           </div>

           {/* Events Tracks */}
           <div className="w-full h-full flex flex-col justify-center gap-2 z-10 py-4">
               {events.map((evt) => {
                   const isBurn = evt.type === 'BURN';
                   const isCooldown = evt.type === 'COOLDOWN';
                   return (
                       <div key={evt.id} className="relative h-6 w-full group">
                           <div 
                             className={`absolute h-full rounded flex items-center justify-center text-[10px] font-bold overflow-hidden whitespace-nowrap px-1 border cursor-pointer transition-all hover:scale-[1.02] hover:z-20
                                ${isBurn ? 'bg-orange-500/20 text-orange-400 border-orange-500/50' : 
                                  isCooldown ? 'bg-cyan-500/10 text-cyan-500 border-cyan-500/30' : 
                                  'bg-neutral-800/80 text-neutral-400 border-neutral-700'}`}
                             style={{ 
                                 left: `${getLeftPct(evt.startTime)}%`, 
                                 width: `${getWidthPct(evt.startTime, evt.duration)}%`
                             }}
                             title={`${evt.satellite} - ${evt.type} (${evt.duration}s)`}
                           >
                               {isBurn && <Zap className="w-3 h-3 mr-1" />}
                               {isCooldown && <Clock className="w-3 h-3 justify-center" />}
                               {evt.type === 'BLACKOUT' && 'LOS'}
                           </div>

                           {/* Invisible Hover Tooltip */}
                           <div className="absolute hidden group-hover:block bottom-full mb-1 bg-black border border-neutral-700 text-xs p-2 rounded shadow-xl min-w-[120px] z-50"
                                style={{ left: `${Math.min(90, getLeftPct(evt.startTime))}%` }}
                           >
                                <p className="font-bold text-neutral-200">{evt.satellite}</p>
                                <p className="text-neutral-400">{evt.type} • {evt.duration}s</p>
                                {evt.details && <p className="text-orange-400 mt-1">{evt.details}</p>}
                           </div>
                       </div>
                   )
               })}
           </div>
       </div>
    </div>
  );
}
