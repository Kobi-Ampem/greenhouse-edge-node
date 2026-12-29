"""Experiment 3: a flaky link. Random 1 to 5 s drops at different average intervals, two
simulated hours each. Counts readings taken while the link was down (a sender without a buffer
loses them), readings in flight at a drop (QoS 1 resends them; QoS 0 would lose them),
duplicates the ingestor removed, and unexplained gaps.

python experiments/flaky_link.py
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


def main():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    broker = subprocess.Popen([sys.executable, "-m", "ingest.broker", str(port)], cwd=ROOT,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    print("| mean time between drops s | connections | taken while down (lost without a buffer) | in flight at a drop (resent) | duplicates removed | delivered | unexplained |")
    print("|---|---|---|---|---|---|---|")
    try:
        for mean in (600, 300, 120, 60, 30):
            device = f"flaky{mean}"
            ing = Ingestor("127.0.0.1", port, client_id=f"ingest-{device}")
            ing.start()
            time.sleep(0.2)
            out = subprocess.run([str(ROOT / "build-rel/node-sim"), "--broker", f"127.0.0.1:{port}",
                                  "--device", device, "--hours", "2", "--flaky", str(mean)],
                                 capture_output=True, text=True)
            node = json.loads(out.stdout)
            key = f"{device}/boot1"
            deadline = time.time() + 30
            while time.time() < deadline and ing.report().get(key, {}).get("received", 0) < 7200 - node["dropped"]:
                time.sleep(0.05)
            ing.stop()
            rep = ing.report()[key]
            print(f"| {mean} | {node['connects']} | {node['outage_s']} | {node['resent']} | {rep['duplicates']} | "
                  f"{rep['received']} of 7200 | {rep['unexplained']} |", flush=True)
    finally:
        broker.terminate()


if __name__ == "__main__":
    main()
