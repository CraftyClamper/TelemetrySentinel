from collections import deque
from typing import Dict, Any, Tuple
import numpy as np
from sklearn.ensemble import IsolationForest

class TelemetryAnomalyDetector:
    def __init__(self, window_size: int = 120, min_samples: int = 20):
        self.window = deque(maxlen=window_size)
        self.min_samples = min_samples
        self.model = IsolationForest(contamination=0.08, random_state=42)
        self.samples_since_fit = 0

    def evaluate(self, sample: Dict[str, Any]) -> Tuple[bool, float, str]:
        features = [
            float(sample["cpu_percent"]),
            float(sample["ram_percent"]),
            float(sample["disk_queue"]),
        ]
        self.window.append(features)
        self.samples_since_fit += 1

        # Warmup phase before ML model has enough baseline data
        if len(self.window) < self.min_samples:
            return False, 0.0, "Calibrating baseline"

        # Retrain Isolation Forest every 10 samples on the rolling window
        if self.samples_since_fit >= 10:
            X = np.array(self.window)
            self.model.fit(X)
            self.samples_since_fit = 0

        current = np.array([features])
        prediction = self.model.predict(current)[0]  # -1 = anomaly, 1 = normal
        raw_score = float(-self.model.decision_function(current)[0])  # Higher = more anomalous

        reasons = []
        if features[0] > 80.0:
            reasons.append(f"High CPU ({features[0]:.1f}%)")
        if features[1] > 88.0:
            reasons.append(f"High RAM ({features[1]:.1f}%)")
        if features[2] > 2.0:
            reasons.append(f"Disk Queue Surge ({features[2]:.2f})")

        is_anomaly = bool(prediction == -1 or len(reasons) > 0)
        reason_text = ", ".join(reasons) if reasons else ("Multivariate ML outlier" if is_anomaly else "Normal")

        return is_anomaly, round(raw_score, 4), reason_text
