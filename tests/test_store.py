"""Readings stored in tsdb-crashsafe through tsdbd (needs its binary: TSDBD or a sibling checkout)."""
import os
import subprocess
import time
from pathlib import Path

import pytest

from conftest import ROOT, run_node
from ingest.record import Reading
from ingest.store import TsdbStore
from ingest.subscriber import Ingestor

TSDBD = Path(os.environ.get("TSDBD", ROOT.parent / "tsdb-crashsafe" / "build" / "tsdbd"))


@pytest.fixture
def tsdbd(tmp_path):
    if not TSDBD.exists():
        pytest.skip("tsdbd not found: build tsdb-crashsafe or set TSDBD")
    sock = tmp_path / "tsdb.sock"
    p = subprocess.Popen([str(TSDBD), str(tmp_path / "db"), str(sock)], stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL)
    for _ in range(100):
        if sock.exists():
            break
        time.sleep(0.05)
    yield str(sock)
    p.terminate()
    p.wait(5)


def reading(seq, epoch, temp=24.5):
    return Reading("node01", 1, seq, seq * 1000, epoch, {"temp_c": temp, "humidity_pct": 60.0,
                   "tank_level_mm": 500.0, "light_raw": 0.0}, 0, 0, False, False, 0)


def test_values_round_trip_exactly(tsdbd):
    s = TsdbStore(tsdbd, batch=2)
    s.write(reading(0, 1_000, temp=24.3))
    s.write(reading(1, 2_000, temp=None))  # a failed read: no point stored
    s.sync()
    assert s.query("node01.temp_c", 0, 10_000) == [(1_000, 24.3)]
    assert [ts for ts, _ in s.query("node01.state", 0, 10_000)] == [1_000, 2_000]
    assert s.stored == 2
    s.close()


def test_time_before_the_clock_is_set_comes_from_the_boot_anchor(tsdbd):
    s = TsdbStore(tsdbd)
    s.timestamp(reading(10, 1_798_761_610_000))              # clock known at uptime 10 s
    assert s.timestamp(reading(3, 0)) == 1_798_761_603_000   # same boot, clock unknown
    s.close()


def test_node_to_storage(broker, tsdbd):
    store = TsdbStore(tsdbd, batch=100)
    ing = Ingestor("127.0.0.1", broker, sink=store.write)
    ing.start()
    time.sleep(0.3)
    run_node(broker, "--hours", "0.25", "--outage", "200:300")
    deadline = time.time() + 30
    while time.time() < deadline and ing.report().get("node01/boot1", {}).get("received", 0) < 900:
        time.sleep(0.05)
    ing.stop()
    store.sync()
    epoch = 1_798_761_600_000
    points = store.query("node01.tank_level_mm", epoch, epoch + 900_000)
    assert store.stored == 900
    assert len(points) > 890  # a few ultrasonic reads fail (null) by design: ~0.5%
    assert ing.report()["node01/boot1"]["unexplained"] == 0
    store.close()


def test_dashboard_renders_every_chart(tsdbd):
    from ingest import dashboard
    s = TsdbStore(tsdbd)
    for i in range(10):
        s.write(reading(i, 1_000 + i * 1_000, temp=24.0 + i))
    s.sync()
    page = dashboard.render(s, "node01", 0, 100_000)
    assert page.count("<svg") == 4
    assert "latest 33" in page and "<script" not in page
    s.close()
