/**
 * ODIN Data Service
 * Uses the real backend API for snapshot/map data.
 * Falls back to MockDataService for UI panels not yet backed by live endpoints.
 */

import { MockDataService } from './mockData';
import type {
  SnapshotResponse,
  ConjunctionEvent,
  TelemetryData,
  TimelineEvent,
} from './mockData';

export type { SnapshotResponse, ConjunctionEvent, TelemetryData, TimelineEvent };

// In dev, Vite proxies /api/* → localhost:5000.
// In Docker, nginx proxies /api/* → backend:5000.
// No base URL needed either way.
const API = '';

async function fetchSnapshot(): Promise<SnapshotResponse> {
  const res = await fetch(`${API}/api/visualization/snapshot`);
  if (!res.ok) throw new Error(`snapshot ${res.status}`);
  const data = await res.json();
  // Backend returns fuel_kg and status directly — matches our type.
  return data as SnapshotResponse;
}

export const DataService = {
  async getSnapshot(): Promise<SnapshotResponse> {
    try {
      return await fetchSnapshot();
    } catch {
      return { timestamp: new Date().toISOString(), satellites: [], debris_cloud: [] };
    }
  },

  getConjunctions(): Promise<ConjunctionEvent[]> {
    return MockDataService.getConjunctions();
  },

  getTelemetry(): Promise<TelemetryData[]> {
    return MockDataService.getTelemetry();
  },

  getTimelineEvents(): Promise<TimelineEvent[]> {
    return MockDataService.getTimelineEvents();
  },
};
