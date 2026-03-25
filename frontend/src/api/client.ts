/**
 * ODIN Data Service — all live backend data, no mocks.
 */

export interface SatelliteData {
  id: string;
  lat: number;
  lon: number;
  fuel_kg: number;
  status: string;
}

export interface SnapshotResponse {
  timestamp: string;
  satellites: SatelliteData[];
  debris_cloud: [string, number, number, number][];
}

export interface ConjunctionEvent {
  sat_id: string;
  deb_id: string;
  tca_minutes: number;
  miss_dist_km: number;
  rel_x: number;
  rel_y: number;
  rel_z: number;
  critical: boolean;
}

export interface BurnEvent {
  sat_id: string;
  burn_id: string;
  burn_time_unix: number;
  executed: boolean;
}

export interface TelemetryData {
  time: string;
  fuel: number;
  dv: number;
  avoidances: number;
}

export interface TimelineEvent {
  id: string;
  satellite: string;
  type: 'BURN' | 'COOLDOWN' | 'BLACKOUT';
  start: number;
  end: number;
  label: string;
}

const API = '';

export const DataService = {
  async getSnapshot(): Promise<SnapshotResponse> {
    try {
      const res = await fetch(`${API}/api/visualization/snapshot`);
      if (!res.ok) throw new Error(`snapshot ${res.status}`);
      return await res.json();
    } catch {
      return { timestamp: new Date().toISOString(), satellites: [], debris_cloud: [] };
    }
  },

  async getConjunctions(): Promise<ConjunctionEvent[]> {
    try {
      const res = await fetch(`${API}/api/visualization/cdms`);
      if (!res.ok) return [];
      const data = await res.json();
      return data.cdms ?? [];
    } catch {
      return [];
    }
  },

  async getBurns(): Promise<BurnEvent[]> {
    try {
      const res = await fetch(`${API}/api/visualization/burns`);
      if (!res.ok) return [];
      const data = await res.json();
      return data.burns ?? [];
    } catch {
      return [];
    }
  },

  async getTelemetry(): Promise<TelemetryData[]> {
    // Derive from snapshot: aggregate fuel usage across constellation
    try {
      const snap = await this.getSnapshot();
      const now = new Date(snap.timestamp);
      const totalFuel = snap.satellites.reduce((s, sat) => s + sat.fuel_kg, 0);
      const totalDv = (snap.satellites.length * 50.0 - totalFuel) * 0.06; // rough dv estimate
      const avoidances = snap.satellites.filter(s => s.status !== 'NOMINAL').length;
      return [{
        time: now.toISOString(),
        fuel: totalFuel,
        dv: Math.round(totalDv * 1000) / 1000,
        avoidances,
      }];
    } catch {
      return [];
    }
  },

  async getTimelineEvents(): Promise<TimelineEvent[]> {
    // Build timeline from real burn data
    try {
      const burns = await this.getBurns();
      const events: TimelineEvent[] = [];
      for (const b of burns) {
        events.push({
          id: b.burn_id,
          satellite: b.sat_id,
          type: 'BURN',
          start: b.burn_time_unix,
          end: b.burn_time_unix + 10,
          label: b.burn_id,
        });
        // 600s cooldown after each burn
        events.push({
          id: b.burn_id + '_cd',
          satellite: b.sat_id,
          type: 'COOLDOWN',
          start: b.burn_time_unix + 10,
          end: b.burn_time_unix + 610,
          label: 'Cooldown',
        });
      }
      return events;
    } catch {
      return [];
    }
  },
};
