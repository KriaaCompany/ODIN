import { useState } from 'react';
import { Activity, Satellite, Settings, Crosshair, Terminal, Database } from 'lucide-react';
import GroundTrackMap from './components/Map';
import BullseyePlot from './components/BullseyePlot';
import Telemetry from './components/Telemetry';
import Timeline from './components/Timeline';
import HeaderClock from './components/HeaderClock';
import SettingsModal from './components/SettingsModal';

function App() {
  const [activeTab, setActiveTab] = useState('DASHBOARD');
  const [showSettings, setShowSettings] = useState(false);

  return (
    <div className="w-full h-full bg-[var(--color-orbit-dark)] text-[var(--color-text-main)] overflow-hidden font-sans flex flex-col relative">
      {/* Top Navigation Bar - Minimal, Serious */}
      <header className="h-12 bg-[#0a0f18] border-b border-[var(--color-orbit-border)] flex items-center justify-between px-4 shrink-0 z-50">
        <div className="flex items-center gap-4">
          <Satellite className="text-[var(--color-safe)] w-5 h-5" />
          <h1 className="text-sm font-bold tracking-widest text-[#f8fafc]">
            ODIN <span className="text-[var(--color-text-muted)] font-mono ml-2">v2.4.0</span>
          </h1>
          <div className="mx-2 h-4 w-[1px] bg-[var(--color-orbit-border)]"></div>
          <div className="px-2 py-0.5 bg-[var(--color-safe)]/10 border border-[var(--color-safe)]/30 text-[var(--color-safe)] text-[10px] font-mono tracking-wider flex items-center gap-2">
            <span className="w-1.5 h-1.5 bg-[var(--color-safe)] animate-pulse"></span>
            SYS: NOMINAL
          </div>
        </div>
        
        <nav className="flex items-center space-x-1 h-full">
          {['DASHBOARD', 'CONJUNCTIONS', 'MANEUVERS', 'TELEMETRY'].map(tab => (
            <button 
              key={tab}
              className={`h-full px-4 text-[11px] font-bold tracking-widest transition-colors border-b-2 ${activeTab === tab ? 'border-[var(--color-safe)] text-[var(--color-safe)] bg-[var(--color-orbit-panel)]' : 'border-transparent text-[var(--color-text-muted)] hover:text-[#f8fafc] hover:bg-[#1e293b]/50'}`}
              onClick={() => setActiveTab(tab)}
            >
              {tab}
            </button>
          ))}
        </nav>

        <div className="flex items-center gap-6 text-[var(--color-text-muted)]">
          <HeaderClock />
          <button onClick={() => setShowSettings(true)} className="hover:text-[#f8fafc] transition-colors hover:rotate-90 transform duration-300">
            <Settings className="w-4 h-4" />
          </button>
        </div>
      </header>

      {showSettings && <SettingsModal onClose={() => setShowSettings(false)} />}

      {/* Main Content Area - Strict Grid Layout */}
      <main className="flex-1 flex w-full h-full overflow-hidden bg-[#000000] relative">
        
        {activeTab === 'DASHBOARD' && (
          <>
            <aside className="w-64 flex flex-col border-r border-[var(--color-orbit-border)] bg-[var(--color-orbit-panel)] z-10 shadow-xl overflow-y-auto">
              <div className="p-4 border-b border-[var(--color-orbit-border)]">
                <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-3 flex items-center gap-2">
                  <Database className="w-3 h-3" />
                  Network Status
                </h2>
                <div className="space-y-2">
                  <div className="flex justify-between items-center text-xs">
                    <span className="text-[#94a3b8]">Active Nodes</span>
                    <span className="font-mono text-[var(--color-safe)] font-semibold">50/50</span>
                  </div>
                  <div className="flex justify-between items-center text-xs">
                    <span className="text-[#94a3b8]">Tracked Objects</span>
                    <span className="font-mono text-[var(--color-warning)] font-semibold">12,402</span>
                  </div>
                  <div className="flex justify-between items-center text-xs pt-1 border-t border-[var(--color-orbit-border)] mt-1">
                    <span className="text-[#94a3b8]">Critical Alerts</span>
                    <span className="font-mono text-[var(--color-critical)] font-bold animate-pulse">03</span>
                  </div>
                </div>
              </div>

              <div className="flex-1 p-4">
                <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-3 flex items-center gap-2">
                  <Terminal className="w-3 h-3" />
                  Event Log
                </h2>
                <div className="space-y-3 font-mono text-[10px]">
                  <div className="flex gap-2">
                    <span className="text-[var(--color-text-muted)]">12:04:11</span>
                    <span className="text-[var(--color-info)]">[INFO]</span>
                    <span className="text-[#e2e8f0]">SAT-A04 Maneuver computed</span>
                  </div>
                  <div className="flex gap-2">
                    <span className="text-[var(--color-text-muted)]">12:03:59</span>
                    <span className="text-[var(--color-critical)]">[WARN]</span>
                    <span className="text-[#e2e8f0]">TCA &lt; 1km DEB-99421</span>
                  </div>
                  <div className="flex gap-2">
                    <span className="text-[var(--color-text-muted)]">12:01:22</span>
                    <span className="text-[var(--color-safe)]">[OK]</span>
                    <span className="text-[#e2e8f0]">Telemetry block RX</span>
                  </div>
                </div>
              </div>
            </aside>

            {/* Center/Right Area */}
            <div className="flex-1 flex flex-col relative h-full">
              {/* Top Section: Map & Side Panels */}
              <div className="flex-1 flex relative">
                <div className="flex-1 relative z-0 border-r border-[var(--color-orbit-border)]">
                  <GroundTrackMap />
                  <div className="absolute top-4 left-4 pointer-events-none z-10">
                    <div className="bg-[var(--color-orbit-panel)]/90 backdrop-blur border border-[var(--color-orbit-border)] px-3 py-1.5 text-[10px] font-mono font-bold tracking-widest text-[#f8fafc]">
                      NSTRK GLOBAL MAP :: ECI J2000
                    </div>
                  </div>
                </div>

                <div className="w-80 flex flex-col bg-[var(--color-orbit-panel)] z-10 shadow-[-5px_0_15px_rgba(0,0,0,0.5)]">
                  <div className="flex-1 flex flex-col border-b border-[var(--color-orbit-border)]">
                    <div className="p-3 border-b border-[var(--color-orbit-border)] bg-[#0f1522] flex justify-between items-center">
                      <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase flex items-center gap-2">
                        <Crosshair className="w-3 h-3 text-[var(--color-warning)]" />
                        Conjunction Profile
                      </h2>
                      <span className="text-[9px] font-mono bg-[#1e293b] text-[#cbd5e1] px-1.5 py-0.5">SAT-Alpha-04</span>
                    </div>
                    <div className="flex-1 p-2 bg-[#000000] relative overflow-hidden">
                      <BullseyePlot />
                    </div>
                  </div>

                  <div className="flex-1 flex flex-col h-[35%]">
                    <div className="p-3 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                      <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase flex items-center gap-2">
                        <Activity className="w-3 h-3 text-[var(--color-safe)]" />
                        Node Telemetry
                      </h2>
                    </div>
                    <div className="flex-1 p-2 relative bg-[#000000] overflow-hidden">
                      <Telemetry />
                    </div>
                  </div>
                </div>
              </div>

              <div className="h-48 bg-[var(--color-orbit-panel)] border-t border-[var(--color-orbit-border)] flex flex-col shrink-0 z-20 shadow-[0_-5px_15px_rgba(0,0,0,0.5)]">
                <div className="px-4 py-2 border-b border-[var(--color-orbit-border)] bg-[#0a0f18] flex justify-between items-center">
                  <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase">
                    Maneuver Sequence Planner
                  </h2>
                  <div className="text-[10px] font-mono text-[var(--color-text-muted)]">
                    Horizon: +24H
                  </div>
                </div>
                <div className="flex-1 bg-[#000000] p-2 relative overflow-hidden">
                  <Timeline />
                </div>
              </div>
            </div>
          </>
        )}

        {activeTab === 'CONJUNCTIONS' && (
          <div className="flex-1 flex bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
             <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
                 <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                     <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase flex items-center gap-2">
                        <Crosshair className="w-4 h-4 text-[var(--color-critical)]" />
                        Active Conjunctions (CDM)
                     </h2>
                 </div>
                 <div className="flex-1 bg-black p-4 relative overflow-hidden">
                     <BullseyePlot />
                 </div>
             </div>
             <div className="w-96 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
                <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                    <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">Top Threats</h2>
                </div>
                <div className="flex-1 p-4 flex items-center justify-center text-neutral-600 text-sm font-mono">
                   Data feed initializing...
                </div>
             </div>
          </div>
        )}

        {activeTab === 'MANEUVERS' && (
          <div className="flex-1 flex flex-col bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
             <div className="h-64 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl shrink-0">
                 <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0a0f18] flex justify-between items-center">
                     <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase flex items-center gap-2">
                        Orbit Maneuver Timeline
                     </h2>
                 </div>
                 <div className="flex-1 bg-black p-4 relative overflow-hidden">
                     <Timeline />
                 </div>
             </div>
             <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl overflow-hidden">
                <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                    <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">Upcoming Burn Schedule</h2>
                </div>
                <div className="flex-1 p-4 flex items-center justify-center text-neutral-600 text-sm font-mono">
                   Schedule sync pending...
                </div>
             </div>
          </div>
        )}

        {activeTab === 'TELEMETRY' && (
          <div className="flex-1 flex bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
             <div className="w-[400px] bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
                 <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                     <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase flex items-center gap-2">
                        <Activity className="w-4 h-4 text-[var(--color-safe)]" />
                        Fleet Telemetrics
                     </h2>
                 </div>
                 <div className="flex-1 bg-black p-4 relative overflow-hidden">
                     <Telemetry />
                 </div>
             </div>
             <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl overflow-hidden">
                <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                    <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">Node Diagnostics List</h2>
                </div>
                <div className="flex-1 p-4 flex items-center justify-center text-neutral-600 text-sm font-mono">
                   Subsystem datalink offline
                </div>
             </div>
          </div>
        )}

      </main>
    </div>
  );
}

export default App;
