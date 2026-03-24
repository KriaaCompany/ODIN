import { X } from "lucide-react";

interface SettingsModalProps {
  onClose: () => void;
}

export default function SettingsModal({ onClose }: SettingsModalProps) {
  return (
    <div className="fixed inset-0 z-[100] flex items-center justify-center bg-black/80 backdrop-blur-sm p-4">
      <div className="bg-[var(--color-orbit-panel)] border border-[var(--color-orbit-border)] w-full max-w-md shadow-2xl flex flex-col">
        <div className="flex items-center justify-between p-4 border-b border-[var(--color-orbit-border)] bg-[#0a0f18]">
          <h2 className="text-sm font-bold text-[#f8fafc] tracking-widest uppercase">
            System Settings
          </h2>
          <button
            onClick={onClose}
            className="text-[var(--color-text-muted)] hover:text-[#f8fafc] transition-colors"
          >
            <X className="w-5 h-5" />
          </button>
        </div>
        <div className="p-6 space-y-6">
          <div className="space-y-4">
            <div>
              <label className="block text-xs font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-2">
                Telemetry Refresh Rate
              </label>
              <select className="w-full bg-[#000000] border border-[var(--color-orbit-border)] text-sm text-[var(--color-text-main)] p-2 outline-none focus:border-[var(--color-safe)]">
                <option>1000ms (High)</option>
                <option>5000ms (Normal)</option>
                <option>15000ms (Low)</option>
              </select>
            </div>
            <div>
              <label className="block text-xs font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-2">
                Conjunction Alarm Threshold
              </label>
              <select className="w-full bg-[#000000] border border-[var(--color-orbit-border)] text-sm text-[var(--color-text-main)] p-2 outline-none focus:border-[var(--color-safe)]">
                <option>1 km (Critical)</option>
                <option>5 km (Warning)</option>
                <option>10 km (Elevated)</option>
              </select>
            </div>
            <div>
              <label className="block text-xs font-bold text-[var(--color-text-muted)] tracking-widest uppercase mb-2">
                API Endpoint
              </label>
              <input
                type="text"
                defaultValue="http://localhost:8001/api"
                className="w-full bg-[#000000] border border-[var(--color-orbit-border)] text-sm text-[var(--color-text-main)] p-2 outline-none focus:border-[var(--color-safe)] font-mono"
              />
            </div>
          </div>
        </div>
        <div className="p-4 border-t border-[var(--color-orbit-border)] bg-[#0a0f18] flex justify-end gap-3">
          <button
            onClick={onClose}
            className="px-4 py-2 text-xs font-bold tracking-widest text-[var(--color-text-muted)] hover:text-[#f8fafc] transition-colors"
          >
            CANCEL
          </button>
          <button
            onClick={onClose}
            className="px-4 py-2 text-xs font-bold tracking-widest bg-[var(--color-safe)] text-black hover:bg-emerald-400 transition-colors"
          >
            APPLY SETTINGS
          </button>
        </div>
      </div>
    </div>
  );
}
