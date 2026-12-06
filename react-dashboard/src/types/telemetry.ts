export interface TelemetryPoint {
  timestamp: number;
  timeLabel?: string;
  cpu_percent: number;
  ram_percent: number;
  disk_queue: number;
  interval_ms: number;
  is_anomaly: boolean;
  anomaly_score: number;
  reason: string;
  cpp_connected: boolean;
}

export interface AnomalyRecord {
  id: number;
  timestamp: number;
  cpu_percent: number;
  ram_percent: number;
  disk_queue: number;
  anomaly_score: number;
  reason: string;
}
