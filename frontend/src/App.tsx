import { useState, useEffect, useRef } from "react";
import { useResize } from "./hooks/useResize";
import {
  Activity,
  Satellite,
  Settings,
  Crosshair,
  Terminal,
  Database,
} from "lucide-react";
import GroundTrackMap from "./components/Map";
import BullseyePlot from "./components/BullseyePlot";
import Telemetry from "./components/Telemetry";
import Timeline from "./components/Timeline";
import HeaderClock from "./components/HeaderClock";
import SettingsModal from "./components/SettingsModal";
import { DataService } from "./api/client";
import type { SnapshotResponse } from "./api/client";

function App() {
  const [activeTab, setActiveTab] = useState("DASHBOARD");
  const [showSettings, setShowSettings] = useState(false);
  const [snapshot, setSnapshot] = useState<SnapshotResponse | null>(null);
  const [selectedSatId, setSelectedSatId] = useState<string | null>(null);

  // Resize refs
  const rightPanelRef  = useRef<HTMLDivElement>(null);
  const timelinePanelRef = useRef<HTMLDivElement>(null);
  const leftPanelRef   = useRef<HTMLDivElement>(null);

  const dragRightHandle    = useResize(rightPanelRef,    'x', true,  200, 600);
  const dragTimelineHandle = useResize(timelinePanelRef, 'y', true,  80,  400);
  const dragLeftHandle     = useResize(leftPanelRef,     'x', false, 160, 400);

  useEffect(() => {
    let mounted = true;
    const fetch = async () => {
      const snap = await DataService.getSnapshot();
      if (mounted) setSnapshot(snap);
    };
    fetch();
    const id = setInterval(fetch, 2000);
    return () => {
      mounted = false;
      clearInterval(id);
    };
  }, []);

  return (
    <div className="w-full h-full bg-[var(--color-orbit-dark)] text-[var(--color-text-main)] overflow-hidden font-sans flex flex-col relative">
      <header className="h-12 bg-[#0a0f18] border-b border-[var(--color-orbit-border)] flex items-center justify-between px-4 shrink-0 z-50">
        <div className="flex items-center gap-4">
          <Satellite className="text-[var(--color-safe)] w-5 h-5" />
          <h1 className="text-sm font-bold tracking-widest text-[#f8fafc]">
            ODIN
          </h1>
          <div className="mx-2 h-4 w-[1px] bg-[var(--color-orbit-border)]"></div>
          <div className="px-2 py-0.5 bg-[var(--color-safe)]/10 border border-[var(--color-safe)]/30 text-[var(--color-safe)] text-[10px] font-mono tracking-wider flex items-center gap-2">
            <span className="w-1.5 h-1.5 bg-[var(--color-safe)] animate-pulse"></span>
            SYS: NOMINAL
          </div>
        </div>

        <nav className="flex items-center space-x-1 h-full">
          {["DASHBOARD", "CONJUNCTIONS", "MANEUVERS", "TELEMETRY"].map(
            (tab) => (
              <button
                key={tab}
                className={`h-full px-4 text-[11px] font-bold tracking-widest transition-colors border-b-2 ${activeTab === tab ? "border-[var(--color-safe)] text-[var(--color-safe)] bg-[var(--color-orbit-panel)]" : "border-transparent text-[var(--color-text-muted)] hover:text-[#f8fafc] hover:bg-[#1e293b]/50"}`}
                onClick={() => setActiveTab(tab)}
              >
                {tab}
              </button>
            ),
          )}
        </nav>

        <div className="flex items-center gap-6 text-[var(--color-text-muted)]">
          <HeaderClock />
          <button
            onClick={() => setShowSettings(true)}
            className="hover:text-[#f8fafc] transition-colors hover:rotate-90 transform duration-300"
          >
            <Settings className="w-4 h-4" />
          </button>
        </div>
      </header>

      {showSettings && <SettingsModal onClose={() => setShowSettings(false)} />}

      <main className="flex-1 flex w-full h-full overflow-hidden bg-[#000000] relative">
        {activeTab === "DASHBOARD" && (
          <>
            <aside ref={leftPanelRef} className="w-64 flex flex-col border-r border-[var(--color-orbit-border)] bg-[var(--color-orbit-panel)] z-10 shadow-xl overflow-y-auto relative" style={{ minWidth: 160, maxWidth: 400 }}>
              {/* Left resize handle */}
              <div onMouseDown={dragLeftHandle} className="absolute right-0 top-0 bottom-0 w-1 cursor-col-resize hover:bg-[var(--color-safe)]/40 transition-colors z-20" />
              <div className="p-4 border-b border-[var(--color-orbit-border)]">
                <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-3 flex items-center gap-2">
                  <Database className="w-3 h-3" />
                  Network Status
                </h2>
                <div className="space-y-2">
                  <div className="flex justify-between items-center text-xs">
                    <span className="text-[#94a3b8]">Active Satellites</span>
                    <span className="font-mono text-[var(--color-safe)] font-semibold">
                      {snapshot?.satellites.length ?? 0}
                    </span>
                  </div>
                  <div className="flex justify-between items-center text-xs">
                    <span className="text-[#94a3b8]">Tracked Debris</span>
                    <span className="font-mono text-[var(--color-warning)] font-semibold">
                      {snapshot?.debris_cloud.length ?? 0}
                    </span>
                  </div>
                  <div className="flex justify-between items-center text-xs pt-1 border-t border-[var(--color-orbit-border)] mt-1">
                    <span className="text-[#94a3b8]">Critical Alerts</span>
                    <span className="font-mono text-[var(--color-critical)] font-bold animate-pulse">
                      {snapshot?.satellites.filter(
                        (s) => s.status === "CRITICAL",
                      ).length ?? 0}
                    </span>
                  </div>
                </div>
              </div>

              <div className="flex-1 p-4">
                <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-3 flex items-center gap-2">
                  <Terminal className="w-3 h-3" />
                  Satellites
                </h2>
                <div className="space-y-1">
                  {(snapshot?.satellites ?? []).map((sat) => (
                    <button
                      key={sat.id}
                      onClick={() =>
                        setSelectedSatId(
                          sat.id === selectedSatId ? null : sat.id,
                        )
                      }
                      className={`w-full text-left px-2 py-1.5 rounded text-[10px] font-mono flex items-center justify-between transition-colors
                        ${
                          selectedSatId === sat.id
                            ? "bg-[var(--color-safe)]/20 border border-[var(--color-safe)]/40 text-[var(--color-safe)]"
                            : "hover:bg-[#1e293b] text-[#94a3b8]"
                        }`}
                    >
                      <span className="truncate">{sat.id}</span>
                      <span
                        className={`ml-2 shrink-0 w-1.5 h-1.5 rounded-full ${
                          sat.status === "CRITICAL"
                            ? "bg-red-500"
                            : sat.status === "WARNING"
                              ? "bg-amber-500"
                              : "bg-emerald-500"
                        }`}
                      />
                    </button>
                  ))}
                  {!snapshot?.satellites.length && (
                    <p className="text-[10px] text-[var(--color-text-muted)] font-mono">
                      Awaiting data feed...
                    </p>
                  )}
                </div>
              </div>
            </aside>

            <div className="flex-1 flex flex-col relative h-full">
              <div className="flex-1 flex relative">
                <div className="flex-1 relative z-0 border-r border-[var(--color-orbit-border)]">
                  <GroundTrackMap
                    snapshot={snapshot}
                    selectedSatId={selectedSatId}
                    onSelectSat={setSelectedSatId}
                  />
                  <div className="absolute top-4 left-4 pointer-events-none z-10">
                    <div className="bg-[var(--color-orbit-panel)]/90 backdrop-blur border border-[var(--color-orbit-border)] px-3 py-1.5 text-[10px] font-mono font-bold tracking-widest text-[#f8fafc]">
                      NSTRK GLOBAL MAP :: ECI J2000
                    </div>
                  </div>
                </div>

                <div ref={rightPanelRef} className="w-80 flex flex-col bg-[var(--color-orbit-panel)] z-10 shadow-[-5px_0_15px_rgba(0,0,0,0.5)] relative" style={{ minWidth: 200, maxWidth: 600 }}>
                  {/* Right resize handle */}
                  <div onMouseDown={dragRightHandle} className="absolute left-0 top-0 bottom-0 w-1 cursor-col-resize hover:bg-[var(--color-safe)]/40 transition-colors z-20" />
                  <div className="flex-1 flex flex-col border-b border-[var(--color-orbit-border)]">
                    <div className="p-3 border-b border-[var(--color-orbit-border)] bg-[#0f1522] flex justify-between items-center">
                      <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase flex items-center gap-2">
                        <Crosshair className="w-3 h-3 text-[var(--color-warning)]" />
                        Conjunction Profile
                      </h2>
                      <span className="text-[9px] font-mono bg-[#1e293b] text-[#cbd5e1] px-1.5 py-0.5">
                        {selectedSatId ?? "No selection"}
                      </span>
                    </div>
                    <div className="flex-1 p-2 bg-[#000000] relative overflow-hidden">
                      <BullseyePlot selectedSatId={selectedSatId} />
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
                      <Telemetry
                        snapshot={snapshot}
                        selectedSatId={selectedSatId}
                      />
                    </div>
                  </div>
                </div>
              </div>

              <div ref={timelinePanelRef} className="h-48 bg-[var(--color-orbit-panel)] border-t border-[var(--color-orbit-border)] flex flex-col shrink-0 z-20 shadow-[0_-5px_15px_rgba(0,0,0,0.5)] relative" style={{ minHeight: 80, maxHeight: 400 }}>
                {/* Timeline resize handle */}
                <div onMouseDown={dragTimelineHandle} className="absolute top-0 left-0 right-0 h-1 cursor-row-resize hover:bg-[var(--color-safe)]/40 transition-colors z-20" />
                <div className="px-4 py-2 border-b border-[var(--color-orbit-border)] bg-[#0a0f18] flex justify-between items-center">
                  <h2 className="text-[10px] font-bold text-[var(--color-text-muted)] tracking-widest uppercase">
                    Maneuver Sequence Planner
                  </h2>
                  <div className="text-[10px] font-mono text-[var(--color-text-muted)]">
                    Horizon: +24H
                  </div>
                </div>
                <div className="flex-1 bg-[#000000] p-2 relative overflow-hidden">
                  <Timeline
                    selectedSatId={selectedSatId}
                    onSelectSat={setSelectedSatId}
                  />
                </div>
              </div>
            </div>
          </>
        )}

        {activeTab === "CONJUNCTIONS" && (
          <div className="flex-1 flex bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
            <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase flex items-center gap-2">
                  <Crosshair className="w-4 h-4 text-[var(--color-critical)]" />
                  Active Conjunctions (CDM)
                </h2>
              </div>
              <div className="flex-1 bg-black p-4 relative overflow-hidden">
                <BullseyePlot selectedSatId={selectedSatId} />
              </div>
            </div>
            <div className="w-96 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">
                  Top Threats
                </h2>
              </div>
              <div className="flex-1 p-4 flex items-center justify-center text-neutral-600 text-sm font-mono">
                Data feed initializing...
              </div>
            </div>
          </div>
        )}

        {activeTab === "MANEUVERS" && (
          <div className="flex-1 flex flex-col bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
            <div className="h-64 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl shrink-0">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0a0f18]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">
                  Orbit Maneuver Timeline
                </h2>
              </div>
              <div className="flex-1 bg-black p-4 relative overflow-hidden">
                <Timeline
                  selectedSatId={selectedSatId}
                  onSelectSat={setSelectedSatId}
                />
              </div>
            </div>
            <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl overflow-hidden">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">
                  Upcoming Burn Schedule
                </h2>
              </div>
              <div className="flex-1 p-4 flex items-center justify-center text-neutral-600 text-sm font-mono">
                Schedule sync pending...
              </div>
            </div>
          </div>
        )}

        {activeTab === "TELEMETRY" && (
          <div className="flex-1 flex bg-[var(--color-orbit-dark)] p-6 gap-6 overflow-hidden">
            <div className="w-[400px] bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase flex items-center gap-2">
                  <Activity className="w-4 h-4 text-[var(--color-safe)]" />
                  Fleet Telemetrics
                </h2>
              </div>
              <div className="flex-1 bg-black p-4 relative overflow-hidden">
                <Telemetry snapshot={snapshot} selectedSatId={selectedSatId} />
              </div>
            </div>
            <div className="flex-1 bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] flex flex-col rounded shadow-2xl overflow-hidden">
              <div className="p-4 border-b border-[var(--color-orbit-border)] bg-[#0f1522]">
                <h2 className="text-xs font-bold text-[#f8fafc] tracking-widest uppercase">
                  Node Diagnostics List
                </h2>
              </div>
              <div className="flex-1 p-4 overflow-y-auto">
                {(snapshot?.satellites ?? []).map((sat) => (
                  <button
                    key={sat.id}
                    onClick={() =>
                      setSelectedSatId(sat.id === selectedSatId ? null : sat.id)
                    }
                    className={`w-full text-left px-3 py-2 mb-1 font-mono text-xs flex items-center justify-between transition-colors border
                        ${
                          selectedSatId === sat.id
                            ? "bg-[var(--color-safe)]/10 border-[var(--color-safe)]/40 text-[var(--color-safe)]"
                            : "border-[var(--color-orbit-border)] hover:bg-[#1e293b] text-[#94a3b8]"
                        }`}
                  >
                    <span>{sat.id}</span>
                    <span className="flex items-center gap-3">
                      <span className="text-[var(--color-text-muted)]">
                        {sat.fuel_kg.toFixed(1)} kg
                      </span>
                      <span
                        className={
                          sat.status === "CRITICAL"
                            ? "text-red-400"
                            : sat.status === "WARNING"
                              ? "text-amber-400"
                              : "text-emerald-400"
                        }
                      >
                        {sat.status}
                      </span>
                    </span>
                  </button>
                ))}
                {!snapshot?.satellites.length && (
                  <p className="text-neutral-600 text-sm font-mono text-center mt-8">
                    Awaiting telemetry feed...
                  </p>
                )}
              </div>
            </div>
          </div>
        )}
      </main>
    </div>
  );
}

export default App;
