import { useState, useEffect } from 'react';
import { Clock, Zap, WifiOff } from 'lucide-react';

const COOLDOWN_S = 600;

interface Burn {
  sat_id: string;
  burn_id: string;
  burn_time_unix: number;
  executed: boolean;
}

interface Block {
  id: string;
  satellite: string;
  type: 'BURN' | 'COOLDOWN' | 'BLACKOUT';
  startMs: number;
  endMs: number;
  details?: string;
}

interface Props {
  selectedSatId: string | null;
  onSelectSat: (id: string | null) => void;
}

export default function Timeline({ selectedSatId, onSelectSat }: Props) {
  const [blocks, setBlocks] = useState<Block[]>([]);
  const now = Date.now();
  const timelineStart = now - 30 * 60 * 1000;
  const timelineEnd   = now + 90 * 60 * 1000;
  const totalDuration = timelineEnd - timelineStart;

  useEffect(() => {
    let mounted = true;
    const fetchBurns = async () => {
      try {
        const res = await fetch('/api/visualization/burns');
        if (!res.ok) throw new Error();
        const data = await res.json();
        const burns: Burn[] = data.burns ?? [];
        if (!mounted) return;

        if (burns.length === 0) {
          setBlocks(MOCK_BLOCKS);
          return;
        }

        const newBlocks: Block[] = [];
        for (const b of burns) {
          const startMs = b.burn_time_unix * 1000;
          const endMs   = startMs + 120_000; // 2 min burn
          newBlocks.push({
            id: b.burn_id + '-burn',
            satellite: b.sat_id,
            type: 'BURN',
            startMs, endMs,
            details: b.executed ? 'Executed' : 'Pending',
          });
          // Add 600s cooldown after burn
          newBlocks.push({
            id: b.burn_id + '-cool',
            satellite: b.sat_id,
            type: 'COOLDOWN',
            startMs: endMs,
            endMs:   endMs + COOLDOWN_S * 1000,
          });
        }
        setBlocks(newBlocks);
      } catch {
        if (mounted) setBlocks(MOCK_BLOCKS);
      }
    };
    fetchBurns();
    const id = setInterval(fetchBurns, 5000);
    return () => { mounted = false; clearInterval(id); };
  }, []);

  const getLeftPct  = (ms: number) => Math.max(0, Math.min(100, ((ms - timelineStart) / totalDuration) * 100));
  const getWidthPct = (startMs: number, endMs: number) => {
    const s = ((startMs - timelineStart) / totalDuration) * 100;
    const e = ((endMs   - timelineStart) / totalDuration) * 100;
    return Math.max(0.3, Math.min(100 - s, e - s));
  };

  // Group blocks by satellite
  const satIds = [...new Set(blocks.map(b => b.satellite))];

  return (
    <div className="w-full h-full flex flex-col">
      {/* Header row */}
      <div className="flex text-[9px] font-mono text-neutral-600 px-4 mb-1 shrink-0">
        <div className="w-32 shrink-0">SATELLITE</div>
        <div className="flex-1 relative">
          {[-30, -15, 0, 15, 30, 45, 60, 75, 90].map(min => {
            const pct = ((now + min * 60000 - timelineStart) / totalDuration) * 100;
            if (pct < 0 || pct > 100) return null;
            return (
              <span key={min} className={`absolute -translate-x-1/2 ${min === 0 ? 'text-emerald-500' : ''}`} style={{ left: `${pct}%` }}>
                {min === 0 ? 'NOW' : `${min > 0 ? '+' : ''}${min}m`}
              </span>
            );
          })}
        </div>
      </div>

      {/* Scrollable track area */}
      <div className="flex-1 overflow-y-auto custom-scrollbar px-4 space-y-1">
        {satIds.map(satId => {
          const satBlocks = blocks.filter(b => b.satellite === satId);
          const isSelected = satId === selectedSatId;
          return (
            <div key={satId} className="flex items-center gap-2 h-7">
              {/* Label */}
              <button
                onClick={() => onSelectSat(satId === selectedSatId ? null : satId)}
                className={`w-32 shrink-0 text-left text-[9px] font-mono truncate px-1 py-0.5 rounded transition-colors
                  ${isSelected ? 'text-emerald-400 bg-emerald-500/10' : 'text-neutral-500 hover:text-neutral-300'}`}
              >
                {satId.split('-').slice(-2).join('-')}
              </button>

              {/* Track */}
              <div className="flex-1 h-full relative">
                {/* Now line */}
                <div className="absolute top-0 bottom-0 border-l border-emerald-500/40 z-10"
                     style={{ left: `${getLeftPct(now)}%` }} />

                {satBlocks.map(block => {
                  const left  = getLeftPct(block.startMs);
                  const width = getWidthPct(block.startMs, block.endMs);
                  const past  = block.endMs < now;
                  return (
                    <div
                      key={block.id}
                      className={`absolute top-0.5 bottom-0.5 rounded flex items-center justify-center overflow-hidden border cursor-default
                        ${block.type === 'BURN'
                          ? past ? 'bg-orange-500/10 border-orange-500/20 text-orange-600'
                                 : 'bg-orange-500/25 border-orange-500/60 text-orange-400'
                          : block.type === 'COOLDOWN'
                            ? 'bg-cyan-500/10 border-cyan-500/30 text-cyan-600'
                            : 'bg-red-500/10 border-red-500/30 text-red-600'}`}
                      style={{ left: `${left}%`, width: `${width}%` }}
                      title={`${block.satellite} — ${block.type}${block.details ? ` (${block.details})` : ''}`}
                    >
                      {width > 3 && (
                        block.type === 'BURN'     ? <Zap    className="w-2.5 h-2.5 shrink-0" /> :
                        block.type === 'COOLDOWN' ? <Clock  className="w-2.5 h-2.5 shrink-0" /> :
                                                    <WifiOff className="w-2.5 h-2.5 shrink-0" />
                      )}
                    </div>
                  );
                })}
              </div>
            </div>
          );
        })}

        {satIds.length === 0 && (
          <div className="flex items-center justify-center h-full text-[10px] text-neutral-600 font-mono">
            No burns scheduled — inject test data with --test flag
          </div>
        )}
      </div>
    </div>
  );
}

// Mock blocks shown when backend has no burns yet
const MOCK_BLOCKS: Block[] = (() => {
  const now = Date.now();
  return [
    { id:'m1', satellite:'ISS_(ZARYA)-25544', type:'BURN',     startMs: now-15*60000, endMs: now-13*60000,        details:'Evasion burn' },
    { id:'m2', satellite:'ISS_(ZARYA)-25544', type:'COOLDOWN', startMs: now-13*60000, endMs: now-13*60000+600000  },
    { id:'m3', satellite:'ISS_(ZARYA)-25544', type:'BURN',     startMs: now+20*60000, endMs: now+22*60000,        details:'Recovery burn' },
    { id:'m4', satellite:'ISS_(ZARYA)-25544', type:'COOLDOWN', startMs: now+22*60000, endMs: now+32*60000         },
    { id:'m5', satellite:'ISS_(ZARYA)-25544', type:'BLACKOUT', startMs: now+45*60000, endMs: now+55*60000         },
  ];
})();
