import sqlite3
from pathlib import Path
from typing import List, Dict, Any

DB_PATH = Path(__file__).parent / "telemetry.db"

def init_db() -> None:
    with sqlite3.connect(DB_PATH) as conn:
        conn.execute("""
            CREATE TABLE IF NOT EXISTS anomalies (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                timestamp INTEGER NOT NULL,
                cpu_percent REAL NOT NULL,
                ram_percent REAL NOT NULL,
                disk_queue REAL NOT NULL,
                anomaly_score REAL NOT NULL,
                reason TEXT NOT NULL
            )
        """)
        conn.commit()

def log_anomaly(sample: Dict[str, Any]) -> None:
    with sqlite3.connect(DB_PATH) as conn:
        conn.execute(
            """
            INSERT INTO anomalies (timestamp, cpu_percent, ram_percent, disk_queue, anomaly_score, reason)
            VALUES (?, ?, ?, ?, ?, ?)
            """,
            (
                sample["timestamp"],
                sample["cpu_percent"],
                sample["ram_percent"],
                sample["disk_queue"],
                sample["anomaly_score"],
                sample["reason"],
            ),
        )
        conn.commit()

def get_recent_anomalies(limit: int = 25) -> List[Dict[str, Any]]:
    with sqlite3.connect(DB_PATH) as conn:
        conn.row_factory = sqlite3.Row
        rows = conn.execute(
            "SELECT * FROM anomalies ORDER BY timestamp DESC LIMIT ?", (limit,)
        ).fetchall()
        return [dict(row) for row in rows]
