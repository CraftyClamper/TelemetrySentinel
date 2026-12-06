# 📡 TelemetrySentinel: Real-Time Hardware Observability & Outlier Detection Engine

A multi-language, full-stack systems observability and telemetry analytics pipeline built with **C++20**, **Python (`FastAPI` & `Scikit-Learn`)**, and **React (`TypeScript`)**. Engineered by Blend Zebari (B.Sc. in Informatics, Karlstad University).

---

## 🏗️ System Architecture & Data Pipeline

TelemetrySentinel decouples low-level OS kernel sensor polling from statistical outlier inference and real-time browser visualization across three isolated runtime tiers:

```mermaid
graph TD
    classDef cpp fill:#00599C,stroke:#38bdf8,stroke-width:2px,color:#fff;
    classDef py fill:#238636,stroke:#2ea043,stroke-width:2px,color:#fff;
    classDef ui fill:#8957e5,stroke:#a371f7,stroke-width:2px,color:#fff;

    subgraph Edge Layer [1. C++20 Multi-Threaded Collector - CppCollector]
        Producer[Producer Thread<br>Windows PDH CPU & Disk Queue + GlobalMemoryStatusEx]:::cpp
        Buffer[RingBuffer&lt;TelemetrySample, 256&gt;<br>std::mutex Lock-Guarded Circular Queue]:::cpp
        Consumer[Consumer Thread<br>Winsock2 TCP Streamer - Port 9000]:::cpp
        CmdListener[Control Listener Thread<br>Dynamic Interval Socket - Port 9001]:::cpp
    end

    subgraph Analytics Layer [2. Python FastAPI & Analytics Engine - python-engine]
        Ingest[AsyncIO TCP Server<br>Port 9000 Stream Ingestion]:::py
        ML[TelemetryAnomalyDetector<br>Rolling Isolation Forest & Threshold Scoring]:::py
        DB[(SQLite3 Persistence<br>telemetry.db Incident Log)]:::py
        API[FastAPI REST & WebSocket Hub<br>/ws/telemetry & /api/control/interval]:::py
    end

    subgraph Presentation Layer [3. React + TypeScript Control Room - react-dashboard]
        Dashboard[App.tsx Live Operations UI<br>Recharts 60-Sample Area Stream & Incident Feed]:::ui
    end

    Producer -->|Pushes Samples| Buffer
    Buffer -->|Drains Queue| Consumer
    Consumer -->|JSON Lines over TCP| Ingest
    Ingest --> ML
    ML -->|Persists Outliers| DB
    ML -->|Broadcasts Scored JSON| API
    API <-->|Full-Duplex WebSocket| Dashboard
    Dashboard -->|POST Polling Rate| API
    API -->|SET_INTERVAL Command| CmdListener
    CmdListener -.->|std::atomic Update| Producer
```

---

## ⚙️ Technical Subsystem Breakdowns

### 1. Native C++20 Edge Collector (`./CppCollector/`)
* **Thread-Safe Circular Ring Buffer (`RingBuffer.hpp`):** Implements a fixed-capacity (`256` slots) templated ring buffer protected by `std::mutex`. Decouples hardware sensor polling from network transmission, automatically overwriting the oldest telemetry frame if downstream TCP sockets stall.
* **Windows Kernel Counter Integration (`CppCollector.cpp`):** Queries `\Processor(_Total)\% Processor Time` and `\PhysicalDisk(_Total)\Current Disk Queue Length` via `pdh.lib` alongside `GlobalMemoryStatusEx` physical memory load.
* **Bidirectional Winsock2 Networking (`ws2_32.lib`):** Streams newline-delimited JSON payloads over `127.0.0.1:9000` with automatic reconnection recovery while running a dedicated listener thread on `127.0.0.1:9001` that updates `std::atomic<int> pollIntervalMs` (`100ms`–`5000ms`) in real time.

### 2. Python FastAPI & Anomaly Detection Engine (`./python-engine/`)
* **Rolling Unsupervised Outlier Detection (`anomaly_detector.py`):** Maintains a sliding `deque` window (`120` samples) and periodically retrains a `Scikit-Learn` **Isolation Forest** model (`contamination=0.08`) combined with deterministic hardware threshold rules (`CPU > 80%`, `RAM > 88%`, `Disk Queue > 2.0`).
* **SQLite Incident Persistence (`database.py`):** Automatically initializes `telemetry.db` on startup and logs multivariate outliers with anomaly scores and diagnostic reasons for historical querying (`GET /api/anomalies`).
* **AsyncIO Multiplexing & Control Bridge (`main.py`):** Bridges raw TCP socket ingestion (`port 9000`) directly to connected browser clients over `/ws/telemetry` while exposing `POST /api/control/interval` to forward sampling-rate commands down to the C++ edge agent.

### 3. React + TypeScript Operations Dashboard (`./react-dashboard/`)
* **Typed WebSocket Telemetry Client (`App.tsx` & `src/types/telemetry.ts`):** Consumes live JSON telemetry frames with automatic reconnection handling, maintaining a rolling 60-sample window rendered via `Recharts` area charts.
* **Live Edge Hardware Control:** Allows operators to switch the C++ collector's sampling frequency (`100ms` / `10 Hz` up to `5000ms` / `0.2 Hz`) directly from the browser UI.

---

## 🚀 Step-by-Step Local Deployment Sequence

### 1. Start the C++20 Edge Collector (Visual Studio 2026)
1. Open **`CppCollector/CppCollector.slnx`** inside **Visual Studio 2026** (configured for **`x64`** and **`ISO C++20`**).
2. Press **`Ctrl + F5`** to compile and launch the collector console (`Port 9000` telemetry client / `Port 9001` control listener). Keep this console window running in the background.

### 2. Start the Python FastAPI & Analytics Engine (VS Code Terminal — Tab 1)
1. Open the root **`TelemetrySentinel`** folder inside **VS Code** and open an integrated terminal (**Terminal → New Terminal**).
2. Run the following commands inside that **VS Code terminal** to create an isolated virtual environment, install dependencies, and start the FastAPI server:
   ```powershell
   cd python-engine
   python -m venv venv
   .\venv\Scripts\activate
   pip install -r requirements.txt
   uvicorn main:app --host 127.0.0.1 --port 8000
   ```
   *(Note: If VS Code underlines Python imports in the editor because `venv` is located inside the `python-engine` subfolder, press **`Ctrl + Shift + P`** → select **`Python: Select Interpreter`** → choose **`./python-engine/venv/Scripts/python.exe`** and reload the window).*

### 3. Start the React + TypeScript Dashboard (VS Code Terminal — Tab 2)
1. Open a **second terminal tab** inside **VS Code** (click the **`+`** icon in the top-right corner of the VS Code terminal panel) while keeping Tab 1 active.
2. Run the following commands inside the new **VS Code terminal tab** to install frontend packages and start the Vite development server:
   ```powershell
   cd react-dashboard
   npm install
   npm run dev
   ```
3. Open **`http://localhost:5173`** in your browser to monitor live hardware metrics and adjust the C++ sampling rate.

---
*© 2026 Blend Zebari. All rights reserved.*
