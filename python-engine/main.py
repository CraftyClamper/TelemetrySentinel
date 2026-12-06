import asyncio
import json
import socket
from contextlib import asynccontextmanager
from typing import Set, Dict, Any

from fastapi import FastAPI, WebSocket, WebSocketDisconnect, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel, Field

from database import init_db, log_anomaly, get_recent_anomalies
from anomaly_detector import TelemetryAnomalyDetector

detector = TelemetryAnomalyDetector()
connected_clients: Set[WebSocket] = set()
cpp_connected: bool = False

class IntervalCommand(BaseModel):
    interval_ms: int = Field(..., ge=100, le=5000)

async def broadcast_telemetry(payload: Dict[str, Any]) -> None:
    if not connected_clients:
        return
    message = json.dumps(payload)
    disconnected = set()
    for ws in connected_clients:
        try:
            await ws.send_text(message)
        except Exception:
            disconnected.add(ws)
    connected_clients.difference_update(disconnected)

async def handle_cpp_stream(reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
    global cpp_connected
    cpp_connected = True
    addr = writer.get_extra_info("peername")
    print(f"[PYTHON ENGINE] C++ Collector connected from {addr}")

    try:
        while True:
            line = await reader.readline()
            if not line:
                break

            raw = json.loads(line.decode("utf-8").strip())
            is_anomaly, score, reason = detector.evaluate(raw)

            enriched = {
                **raw,
                "is_anomaly": is_anomaly,
                "anomaly_score": score,
                "reason": reason,
                "cpp_connected": True,
            }

            if is_anomaly:
                log_anomaly(enriched)
                print(f"[ANOMALY] {reason} | Score: {score} | CPU: {raw['cpu_percent']}%")

            await broadcast_telemetry(enriched)
    except Exception as e:
        print(f"[PYTHON ENGINE] Stream closed: {e}")
    finally:
        cpp_connected = False
        print("[PYTHON ENGINE] C++ Collector disconnected.")
        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass

@asynccontextmanager
async def lifespan(app: FastAPI):
    init_db()
    tcp_server = await asyncio.start_server(handle_cpp_stream, "127.0.0.1", 9000)
    print("[PYTHON ENGINE] TCP Ingestion listening on 127.0.0.1:9000")
    yield
    tcp_server.close()
    await tcp_server.wait_closed()

app = FastAPI(title="TelemetrySentinel AI Engine", lifespan=lifespan)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["http://localhost:5173", "http://127.0.0.1:5173"],
    allow_methods=["*"],
    allow_headers=["*"],
)

@app.get("/api/status")
async def get_status():
    return {
        "cpp_connected": cpp_connected,
        "ws_clients": len(connected_clients),
        "window_samples": len(detector.window),
    }

@app.get("/api/anomalies")
async def read_anomalies(limit: int = 25):
    return get_recent_anomalies(limit)

@app.post("/api/control/interval")
async def update_cpp_interval(cmd: IntervalCommand):
    try:
        with socket.create_connection(("127.0.0.1", 9001), timeout=1.5) as sock:
            sock.sendall(f"SET_INTERVAL:{cmd.interval_ms}".encode("utf-8"))
        return {"status": "ok", "interval_ms": cmd.interval_ms}
    except Exception as e:
        raise HTTPException(status_code=503, detail=f"C++ Collector unreachable on port 9001: {e}")

@app.websocket("/ws/telemetry")
async def telemetry_websocket(websocket: WebSocket):
    await websocket.accept()
    connected_clients.add(websocket)
    try:
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        connected_clients.discard(websocket)
