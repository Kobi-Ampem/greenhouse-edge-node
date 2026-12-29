"""Experiment 4: anomaly detectors on labelled simulated faults.

Fault runs: 6 simulated hours, the fault active from hour 3 to hour 4, three seeds per kind.
Clean runs: 24 hours, three seeds, for false alarms. Readings travel node-sim -> broker ->
ingestor, as in production. A fault counts as detected only by a flag raised while it is active:
the jump when a stuck or drifting sensor snaps back at the end is not a detection. False alarms are counted as episodes (flags less than a minute apart
are one episode) per simulated day.

python experiments/detector_sweep.py
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from ingest import detect  # noqa: E402
from ingest.subscriber import Ingestor  # noqa: E402

FAULTS = {"temp_stuck": "temp_c", "temp_spike": "temp_c", "temp_drift": "temp_c", "tank_leak": "tank_level_mm"}
FROM, TO = 3 * 3600, 4 * 3600


def collect(port, device, hours, seed, fault=None):
    got = []
    ing = Ingestor("127.0.0.1", port, sink=got.append, client_id=f"ingest-{device}")
    ing.start()
    time.sleep(0.2)
    args = [str(ROOT / "build-rel/node-sim"), "--broker", f"127.0.0.1:{port}", "--device", device,
            "--hours", str(hours), "--seed", str(seed)]
    if fault:
        args += ["--fault", f"{fault}:{FROM}:{TO}"]
    json.loads(subprocess.run(args, capture_output=True, text=True).stdout)
    n = int(hours * 3600)
    deadline = time.time() + 60
    while len(got) < n and time.time() < deadline:
        time.sleep(0.05)
    ing.stop()
    got.sort(key=lambda r: r.seq)
    return got


def temp_detectors():
    out = {}
    for step in (2.0, 3.0, 5.0):
        for stuck in (300, 600):
            out[f"rules step {step} stuck {stuck}"] = lambda s=step, k=stuck: detect.Rules(s, k)
    for w in (300, 900):
        for z in (4.0, 6.0, 8.0):
            out[f"z-score window {w} z {z}"] = lambda w=w, z=z: detect.RollingZ(w, z)
    for a in (0.01, 0.002):
        for k in (4.0, 6.0, 8.0):
            out[f"EWMA alpha {a} k {k}"] = lambda a=a, k=k: detect.Ewma(a, k)
    return out


def tank_detectors():
    out = {}
    for low in (-8.0, -12.0, -20.0):
        out[f"rate threshold {low} mm/min"] = lambda low=low: detect.Rate(detect.Threshold(low=low), 60)
    for z in (4.0, 6.0):
        out[f"rate z-score window 900 z {z}"] = lambda z=z: detect.Rate(detect.RollingZ(900, z), 60)
        out[f"rate EWMA alpha 0.002 k {z}"] = lambda z=z: detect.Rate(detect.Ewma(0.002, z), 60)
    return out


def flags(make, readings, field):
    d = make()
    return [r.seq for r in readings if d.update(r.values[field])]


def episodes(seqs):
    n, last = 0, None
    for s in seqs:
        if last is None or s - last > 60:
            n += 1
        last = s
    return n


def main():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    broker = subprocess.Popen([sys.executable, "-m", "ingest.broker", str(port)], cwd=ROOT,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    try:
        seeds = (11, 12, 13)
        clean = [collect(port, f"clean{s}", 24, s) for s in seeds]
        faulty = {f: [collect(port, f"{f}{s}", 6, s, f) for s in seeds] for f in FAULTS}
    finally:
        broker.terminate()

    for field, makers, kinds in (("temp_c", temp_detectors(), ("temp_stuck", "temp_spike", "temp_drift")),
                                 ("tank_level_mm", tank_detectors(), ("tank_leak",))):
        print(f"\n{field}")
        print("| detector | false alarms per day | " + " | ".join(f"{k} caught (median delay s)" for k in kinds) + " |")
        print("|---|---|" + "---|" * len(kinds))
        for name, make in makers.items():
            fa = sum(episodes(flags(make, run, field)) for run in clean) / len(clean)
            cells = []
            for k in kinds:
                caught, delays = 0, []
                for run in faulty[k]:
                    hits = [s for s in flags(make, run, field) if FROM <= s < TO]
                    if hits:
                        caught += 1
                        delays.append(hits[0] - FROM)
                delays.sort()
                cells.append(f"{caught}/3 ({delays[len(delays) // 2]})" if delays else "0/3")
            print(f"| {name} | {fa:.1f} | " + " | ".join(cells) + " |", flush=True)


if __name__ == "__main__":
    main()
