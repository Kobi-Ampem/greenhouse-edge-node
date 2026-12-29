"""Anomaly detectors for one series of readings, one value at a time (streaming).

- Rules: a jump too large for the physics between two readings, or a value that does not change
  at all for too long (a stuck sensor reports the same number while real air never does).
- Rolling z-score: how many standard deviations a value is from the mean of the last W values.
- EWMA: an exponentially weighted mean and variance; flags values outside k deviations.
- Threshold: a fixed limit, for example on how fast the tank level may fall (with Rate).

A failed read (None) is skipped. Thresholds are chosen in experiment 4.
"""
import math
from collections import deque


class Rules:
    def __init__(self, max_step: float, stuck_n: int):
        self.max_step, self.stuck_n = max_step, stuck_n
        self.last, self.same = None, 0

    def update(self, x):
        if x is None:
            return False
        flag = False
        if self.last is not None:
            if abs(x - self.last) > self.max_step:
                flag = True
            self.same = self.same + 1 if x == self.last else 1
            if self.same >= self.stuck_n:
                flag = True
        self.last = x
        return flag


class Threshold:
    """Flags values below `low` or above `high` (either may be None)."""

    def __init__(self, low=None, high=None):
        self.low, self.high = low, high

    def update(self, x):
        if x is None:
            return False
        return (self.low is not None and x < self.low) or (self.high is not None and x > self.high)


class RollingZ:
    def __init__(self, window: int, z: float):
        self.z = z
        self.values = deque(maxlen=window)
        self.sum = self.sumsq = 0.0

    def update(self, x):
        if x is None:
            return False
        flag = False
        n = len(self.values)
        if n == self.values.maxlen:
            mean = self.sum / n
            sd = math.sqrt(max(self.sumsq / n - mean * mean, 1e-12))
            flag = abs(x - mean) / sd > self.z
            old = self.values[0]
            self.sum -= old
            self.sumsq -= old * old
        self.values.append(x)
        self.sum += x
        self.sumsq += x * x
        return flag


class Ewma:
    def __init__(self, alpha: float, k: float, warmup: int = 300):
        self.alpha, self.k, self.warmup = alpha, k, warmup
        self.mean = self.var = None
        self.n = 0

    def update(self, x):
        if x is None:
            return False
        self.n += 1
        if self.mean is None:
            self.mean, self.var = x, 0.0
            return False
        d = x - self.mean
        flag = self.n > self.warmup and abs(d) > self.k * math.sqrt(max(self.var, 1e-12))
        # Update after deciding, so the anomaly itself does not hide in the baseline at once.
        self.mean += self.alpha * d
        self.var = (1 - self.alpha) * (self.var + self.alpha * d * d)
        return flag


class Rate:
    """Feeds a detector the change over the last `window` readings instead of the value: a leak
    is a level falling too fast, not a level that is unusual on its own."""

    def __init__(self, detector, window: int = 60):
        self.detector, self.history = detector, deque(maxlen=window + 1)

    def update(self, x):
        if x is None:
            return False
        self.history.append(x)
        if len(self.history) <= self.history.maxlen - 1:
            return False
        return self.detector.update(self.history[-1] - self.history[0])


class Alerts:
    """The detectors chosen in experiment 4, per device, turned into alerts. An alert is raised
    when a condition starts and again only after it has been quiet for `quiet_s` readings, so a
    stuck sensor gives one alert, not one per second."""

    def __init__(self, quiet_s: int = 300):
        self.quiet_s = quiet_s
        self.devices = {}
        self.last_flag = {}   # (device, kind) -> seq of the last flag

    def _detectors(self):
        return {
            "temperature sensor fault (jump or stuck)": ("temp_c", Rules(max_step=3.0, stuck_n=300)),
            "tank falling fast (leak?)": ("tank_level_mm", Rate(Threshold(low=-20.0), 60)),
        }

    def update(self, r) -> list[str]:
        dets = self.devices.setdefault(r.device, self._detectors())
        out = []
        for kind, (field, det) in dets.items():
            if det.update(r.values[field]):
                key = (r.device, kind)
                last = self.last_flag.get(key)
                if last is None or r.seq - last > self.quiet_s:
                    out.append(kind)
                self.last_flag[key] = r.seq
        if r.alarms:
            key = (r.device, f"node alarms {r.alarms}")
            if key not in self.last_flag or r.seq - self.last_flag[key] > self.quiet_s:
                out.append(f"node alarms {r.alarms} (state {r.state})")
            self.last_flag[key] = r.seq
        return out
