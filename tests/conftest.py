import socket
import subprocess
import sys
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
NODE_SIM = ROOT / "build" / "node-sim"


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


@pytest.fixture
def broker():
    port = free_port()
    p = subprocess.Popen([sys.executable, "-m", "ingest.broker", str(port)], cwd=ROOT,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.time() + 10
    while time.time() < deadline:
        try:
            socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
            break
        except OSError:
            time.sleep(0.1)
    yield port
    p.terminate()
    p.wait(5)


def run_node(port: int, *args: str) -> dict:
    import json
    if not NODE_SIM.exists():
        pytest.skip("build node-sim first (make build)")
    out = subprocess.run([str(NODE_SIM), "--broker", f"127.0.0.1:{port}", *args], capture_output=True,
                         text=True, timeout=300)
    return json.loads(out.stdout)
