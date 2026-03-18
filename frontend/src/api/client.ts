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

// In dev, Vite proxies /api/* → localhost:8000.
// In Docker, nginx proxies /api/* → backend:8000.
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
      const snap = await fetchSnapshot();
      // Fall back to mock if backend has no data yet
      if (snap.satellites.length === 0 && snap.debris_cloud.length === 0) {
        return MockDataService.getSnapshot();
      }
      return snap;
    } catch {
      // Backend unavailable — fall back to animated mock
      return MockDataService.getSnapshot();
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
