"""Experiment 2: ring buffer size against outage length, end to end.

For each buffer size and outage: node-sim (90 simulated minutes, the outage starting at minute
10) against a local broker, with the ingestor accounting for every reading. Prints drops,
unexplained gaps and the replay time after the network returns.

python experiments/buffer_sweep.py
"""
import json
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from ingest.subscriber import Ingestor  # noqa: E402

RECORD_BYTES = 56  # sizeof(gh::Record) on the laptop, pinned by Record.SizeIsKnown


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    port = free_port()
    broker = subprocess.Popen([sys.executable, "-m", "ingest.broker", str(port)], cwd=ROOT,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    print("| buffer slots | RAM KB | outage min | dropped | unexplained | replay s |")
    print("|---|---|---|---|---|---|")
    try:
        for buf in (600, 720, 900, 1200, 1800):
            for outage_min in (5, 10, 15, 20, 30):
                device = f"b{buf}o{outage_min}"
                ing = Ingestor("127.0.0.1", port, client_id=f"ingest-{device}")
                ing.start()
                time.sleep(0.2)
                out = subprocess.run([str(ROOT / "build-rel/node-sim"), "--broker", f"127.0.0.1:{port}",
                                      "--device", device, "--hours", "1.5", "--buffer", str(buf),
                                      "--outage", f"600:{outage_min * 60}"], capture_output=True, text=True)
                node = json.loads(out.stdout)
                deadline = time.time() + 30
                key = f"{device}/boot1"
                while time.time() < deadline and \
                        ing.report().get(key, {}).get("received", 0) < 5400 - node["dropped"]:
                    time.sleep(0.05)
                ing.stop()
                rep = ing.report()[key]
                print(f"| {buf} | {buf * RECORD_BYTES / 1024:.1f} | {outage_min} | {node['dropped']} | "
                      f"{rep['unexplained']} | {node['replay_s']} |", flush=True)
    finally:
        broker.terminate()


if __name__ == "__main__":
    main()
