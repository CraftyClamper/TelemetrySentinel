import { useEffect, useState } from "react";
import {
  Activity,
  AlertTriangle,
  Cpu,
  HardDrive,
  MemoryStick,
  Sliders,
  ShieldAlert,
} from "lucide-react";
import {
  ResponsiveContainer,
  AreaChart,
  Area,
  XAxis,
  YAxis,
  Tooltip,
  CartesianGrid,
} from "recharts";
import type { TelemetryPoint, AnomalyRecord } from "./types/telemetry";

const API_BASE = "http://127.0.0.1:8000";
const WS_URL = "ws://127.0.0.1:8000/ws/telemetry";
const INTERVAL_OPTIONS = [100, 250, 500, 1000, 2000, 5000];

export function App() {
  const [history, setHistory] = useState<TelemetryPoint[]>([]);
  const [latest, setLatest] = useState<TelemetryPoint | null>(null);
  const [anomalies, setAnomalies] = useState<AnomalyRecord[]>([]);
  const [wsConnected, setWsConnected] = useState(false);
  const [activeInterval, setActiveInterval] = useState<number>(1000);
  const [commandStatus, setCommandStatus] = useState<string>("");

  const fetchAnomalies = async () => {
    try {
      const res = await fetch(`${API_BASE}/api/anomalies?limit=20`);
      if (res.ok) {
        const data: AnomalyRecord[] = await res.json();
        setAnomalies(data);
      }
    } catch {
      // Backend offline
    }
  };

  useEffect(() => {
    fetchAnomalies();
    let ws: WebSocket | null = null;
    let reconnectTimer: number;

    const connect = () => {
      ws = new WebSocket(WS_URL);

      ws.onopen = () => {
        setWsConnected(true);
      };

      ws.onmessage = (event) => {
        const point: TelemetryPoint = JSON.parse(event.data);
        const formattedTime = new Date(point.timestamp).toLocaleTimeString([], {
          hour12: false,
          hour: "2-digit",
          minute: "2-digit",
          second: "2-digit",
        });

        const enriched: TelemetryPoint = { ...point, timeLabel: formattedTime };
        setLatest(enriched);
        setActiveInterval(point.interval_ms);

        setHistory((prev) => [...prev.slice(-59), enriched]);

        if (point.is_anomaly) {
          fetchAnomalies();
        }
      };

      ws.onclose = () => {
        setWsConnected(false);
        reconnectTimer = window.setTimeout(connect, 2000);
      };

      ws.onerror = () => {
        ws?.close();
      };
    };

    connect();
    return () => {
      clearTimeout(reconnectTimer);
      ws?.close();
    };
  }, []);

  const handleIntervalChange = async (ms: number) => {
    setCommandStatus(`Sending ${ms}ms to C++...`);
    try {
      const res = await fetch(`${API_BASE}/api/control/interval`, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ interval_ms: ms }),
      });
      if (res.ok) {
        setActiveInterval(ms);
        setCommandStatus(`C++ polling rate set to ${ms}ms`);
      } else {
        setCommandStatus("C++ agent unreachable on port 9001");
      }
    } catch {
      setCommandStatus("Python API offline");
    }
  };

  const cppOnline = wsConnected && Boolean(latest?.cpp_connected);

    return (
    <div className="dashboard">
      <header className="header">
        <div className="title-group">
          <h1>
            <Activity size={24} color="#38bdf8" />
            TelemetrySentinel
          </h1>
          <p>Hybrid C++20 Edge Collector • Python Anomaly Analytics • React Live Ops</p>
        </div>

        <div className="status-badges">
          <span className="badge">
            <span className={`dot ${wsConnected ? "online" : "offline"}`} />
            Python Analytics Engine: {wsConnected ? "Connected" : "Offline"}
          </span>
          <span className="badge">
            <span className={`dot ${cppOnline ? "online" : "offline"}`} />
            C++ Edge Agent: {cppOnline ? "Streaming" : "Waiting"}
          </span>
        </div>
      </header>

      <section className="kpi-grid">
        <div className="card">
          <div className="kpi-header">
            <span>CPU UTILIZATION</span>
            <Cpu size={18} color="#38bdf8" />
          </div>
          <div className="kpi-value">
            {latest ? `${latest.cpu_percent.toFixed(1)}%` : "--"}
          </div>
          <div className="kpi-sub">Windows PDH Total Processor Time</div>
        </div>

        <div className="card">
          <div className="kpi-header">
            <span>MEMORY LOAD</span>
            <MemoryStick size={18} color="#a855f7" />
          </div>
          <div className="kpi-value">
            {latest ? `${latest.ram_percent.toFixed(1)}%` : "--"}
          </div>
          <div className="kpi-sub">GlobalMemoryStatusEx Physical Load</div>
        </div>

        <div className="card">
          <div className="kpi-header">
            <span>DISK QUEUE LENGTH</span>
            <HardDrive size={18} color="#10b981" />
          </div>
          <div className="kpi-value">
            {latest ? latest.disk_queue.toFixed(2) : "--"}
          </div>
          <div className="kpi-sub">PhysicalDisk(_Total) I/O Depth</div>
        </div>

        <div className={`card ${latest?.is_anomaly ? "alert-active" : ""}`}>
          <div className="kpi-header">
            <span>ANOMALY DETECTION STATUS</span>
            <ShieldAlert
              size={18}
              color={latest?.is_anomaly ? "#ef4444" : "#10b981"}
            />
          </div>
          <div
            className="kpi-value"
            style={{
              fontSize: "1.35rem",
              color: latest?.is_anomaly ? "#f87171" : "#34d399",
            }}
          >
            {latest ? (latest.is_anomaly ? "ANOMALY DETECTED" : "NOMINAL") : "STANDBY"}
          </div>
          <div className="kpi-sub">
            {latest ? `${latest.reason} (Score: ${latest.anomaly_score})` : "Awaiting stream"}
          </div>
        </div>
      </section>

      <section className="card control-bar">
        <div style={{ display: "flex", alignItems: "center", gap: "10px" }}>
          <Sliders size={18} color="#38bdf8" />
          <div>
            <div style={{ fontWeight: 600, fontSize: "0.92rem" }}>
              C++ Edge Collector Sampling Rate (TCP Port 9001 Control Bridge)
            </div>
            <div style={{ fontSize: "0.78rem", color: "#94a3b8" }}>
              {commandStatus || `Active interval: ${activeInterval}ms`}
            </div>
          </div>
        </div>

        <div className="interval-buttons">
          {INTERVAL_OPTIONS.map((ms) => (
            <button
              key={ms}
              className={`btn ${activeInterval === ms ? "active" : ""}`}
              onClick={() => handleIntervalChange(ms)}
            >
              {ms} ms ({(1000 / ms).toFixed(1)} Hz)
            </button>
          ))}
        </div>
      </section>

      <section className="main-grid">
        <div className="card">
          <div className="section-title">
            <Activity size={18} color="#38bdf8" />
            Real-Time Hardware Telemetry (Last 60 Samples)
          </div>
          <div style={{ width: "100%", height: 320 }}>
            <ResponsiveContainer>
              <AreaChart data={history}>
                <defs>
                  <linearGradient id="cpuGrad" x1="0" y1="0" x2="0" y2="1">
                    <stop offset="5%" stopColor="#38bdf8" stopOpacity={0.35} />
                    <stop offset="95%" stopColor="#38bdf8" stopOpacity={0} />
                  </linearGradient>
                  <linearGradient id="ramGrad" x1="0" y1="0" x2="0" y2="1">
                    <stop offset="5%" stopColor="#a855f7" stopOpacity={0.3} />
                    <stop offset="95%" stopColor="#a855f7" stopOpacity={0} />
                  </linearGradient>
                </defs>
                <CartesianGrid strokeDasharray="3 3" stroke="#1e293b" />
                <XAxis dataKey="timeLabel" stroke="#64748b" fontSize={11} />
                <YAxis domain={[0, 100]} stroke="#64748b" fontSize={11} unit="%" />
                <Tooltip
                  contentStyle={{
                    backgroundColor: "#0f172a",
                    borderColor: "#334155",
                    borderRadius: "8px",
                  }}
                />
                <Area
                  type="monotone"
                  dataKey="cpu_percent"
                  name="CPU %"
                  stroke="#38bdf8"
                  strokeWidth={2}
                  fill="url(#cpuGrad)"
                  isAnimationActive={false}
                />
                <Area
                  type="monotone"
                  dataKey="ram_percent"
                  name="RAM %"
                  stroke="#a855f7"
                  strokeWidth={2}
                  fill="url(#ramGrad)"
                  isAnimationActive={false}
                />
              </AreaChart>
            </ResponsiveContainer>
          </div>
        </div>

        <div className="card">
          <div className="section-title">
            <AlertTriangle size={18} color="#f59e0b" />
            SQLite Anomaly Incident Log ({anomalies.length})
          </div>
          <div className="anomaly-list">
            {anomalies.length === 0 ? (
              <p style={{ color: "#64748b", fontSize: "0.85rem" }}>
                No anomalies logged yet. System operating within normal ML baseline.
              </p>
            ) : (
              anomalies.map((item) => (
                <div
                  key={item.id}
                  className={`anomaly-item ${item.anomaly_score > 0.1 ? "severe" : ""}`}
                >
                  <div className="anomaly-top">
                    <span>{item.reason}</span>
                    <span>Score: {item.anomaly_score.toFixed(3)}</span>
                  </div>
                  <div className="anomaly-meta">
                    {new Date(item.timestamp).toLocaleTimeString()} • CPU:{" "}
                    {item.cpu_percent.toFixed(1)}% | RAM: {item.ram_percent.toFixed(1)}% | Disk:{" "}
                    {item.disk_queue.toFixed(2)}
                  </div>
                </div>
              ))
            )}
          </div>
        </div>
      </section>
    </div>
  );
}

export default App;
