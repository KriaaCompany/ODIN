export interface Satellite {
  id: string;
  lat: number;
  lon: number;
  fuel_kg: number;
  status: 'NOMINAL' | 'WARNING' | 'CRITICAL';
}

export type Debris = [string, number, number, number]; // [ID, Lat, Lon, Alt]

export interface SnapshotResponse {
  timestamp: string;
  satellites: Satellite[];
  debris_cloud: Debris[];
}

export interface ConjunctionEvent {
  id: string;
  tca: number;
  angle: number;
  missDistance: number;
  risk: 'safe' | 'warning' | 'critical';
  fill: string;
  size: number;
}

export interface TelemetryData {
  time: string;
  fuel: number;
  collisions: number;
}

export interface TimelineEvent {
    id: string;
    satellite: string;
    type: 'BURN' | 'COOLDOWN' | 'BLACKOUT';
    startTime: number;
    duration: number; // in seconds
    details?: string;
}

export class MockDataService {
  private static sats: Satellite[] = Array.from({ length: 50 }).map((_, i) => ({
    id: `SAT-Alpha-${(i + 1).toString().padStart(2, '0')}`,
    lat: Math.random() * 180 - 90,
    lon: Math.random() * 360 - 180,
    fuel_kg: 40 + Math.random() * 10,
    status: 'NOMINAL',
  }));

  // Generating 10k debris points with natural spherical distribution
  private static debris: Debris[] = Array.from({ length: 15000 }).map((_, i) => {
    const isEquatorialBand = Math.random() > 0.8;
    const u = Math.random();
    const v = Math.random();
    
    const lon = u * 360 - 180;
    // Proper uniform spherical distribution for latitude
    let lat = Math.asin(2 * v - 1) * (180 / Math.PI);
    
    // Add a dense equatorial debris ring for visual flair
    if (isEquatorialBand) {
        lat = (Math.random() - 0.5) * 30; // +/- 15 degrees
    }

    return [
      `DEB-${i}`,
      lat,
      lon,
      300 + Math.random() * 500, 
    ];
  });

  private static conjunctions: ConjunctionEvent[] = Array.from({ length: 40 }).map((_, i) => {
    const tca = Math.random() * 100; // Time to Closest Approach (0-100 mins)
    const angle = Math.random() * 360; // Approach angle
    const missDistance = Math.random() * 15; // 0-15km
    
    let risk: 'safe' | 'warning' | 'critical' = 'safe';
    let fill = '#10b981'; // emerald
    if (missDistance < 1) {
      risk = 'critical';
      fill = '#ef4444'; // red
    } else if (missDistance < 5) {
      risk = 'warning';
      fill = '#f59e0b'; // amber
    }

    return {
      id: `DEB-${1000 + i}`,
      tca,
      angle,
      missDistance,
      risk,
      fill,
      size: Math.max(10, 50 - missDistance * 2) // Closer items are bigger
    };
  });

  private static telemetry: TelemetryData[] = Array.from({ length: 24 }).map((_, i) => ({
    time: `${String(i).padStart(2, '0')}:00`,
    fuel: 5 + Math.random() * 2,
    collisions: Math.floor(Math.random() * 10),
  }));

  private static timelineEvents: TimelineEvent[] = Array.from({ length: 8 }).map((_, i) => {
    const now = Date.now();
    const typeRand = Math.random();
    const type = (typeRand > 0.6 ? 'BURN' : typeRand > 0.3 ? 'COOLDOWN' : 'BLACKOUT') as 'BURN' | 'COOLDOWN' | 'BLACKOUT';
    const offset = (Math.random() - 0.5) * 3600 * 1000; // +/- 30 mins
    return {
        id: `evt-${i}`,
        satellite: `SAT-Alpha-${Math.floor(Math.random() * 50).toString().padStart(2, '0')}`,
        type,
        startTime: now + offset,
        duration: type === 'COOLDOWN' ? 600 : 120 + Math.random() * 300,
        details: type === 'BURN' ? `dV: ${(Math.random() * 5).toFixed(1)} m/s` : undefined
    };
  }).sort((a, b) => a.startTime - b.startTime);

  static getSnapshot(): Promise<SnapshotResponse> {
    // Simulate some movement
    this.sats = this.sats.map(s => {
       let lon = s.lon + 0.1;
       if (lon > 180) lon -= 360;
       return { ...s, lon };
    });

    this.debris = this.debris.map(d => {
       let lon = d[2] + 0.15;
       if (lon > 180) lon -= 360;
       return [d[0], d[1], lon, d[3]];
    });

    return new Promise(resolve => {
      setTimeout(() => {
        resolve({
          timestamp: new Date().toISOString(),
          satellites: this.sats,
          debris_cloud: this.debris,
        });
      }, 50);
    });
  }

  static getConjunctions(): Promise<ConjunctionEvent[]> {
    this.conjunctions = this.conjunctions.map(d => ({
        ...d,
        tca: Math.max(0, d.tca - 0.5),
        angle: d.angle + (Math.random() - 0.5) * 5
    }));
    return new Promise(resolve => setTimeout(() => resolve(this.conjunctions), 50));
  }

  static getTelemetry(): Promise<TelemetryData[]> {
    return new Promise(resolve => setTimeout(() => resolve(this.telemetry), 50));
  }

  static getTimelineEvents(): Promise<TimelineEvent[]> {
    return new Promise(resolve => setTimeout(() => resolve(this.timelineEvents), 50));
  }
}
