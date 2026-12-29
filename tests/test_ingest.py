from pathlib import Path

import pytest

from ingest import gaps, record

ROOT = Path(__file__).resolve().parent.parent


def test_decodes_the_golden_record_from_the_cpp_encoder():
    r = record.decode("node01", (ROOT / "core/tests/golden_record.json").read_bytes())
    assert (r.boot, r.seq, r.uptime_ms, r.epoch_ms) == (3, 17, 12345, 1798761600000)
    assert r.values == {"temp_c": 24.3, "humidity_pct": 61.25, "tank_level_mm": 812.0, "light_raw": 1023.0}
    assert (r.state, r.alarms, r.fan, r.pump, r.dropped) == (1, 4, False, True, 2)


def test_null_is_a_failed_read_and_versions_are_checked():
    r = record.decode("n", b'{"v":1,"b":1,"s":0,"u":0,"t":0,"temp_c":null,"humidity_pct":null,'
                           b'"tank_level_mm":5.00,"light_raw":0.00,"state":1,"alarms":32,"fan":1,"pump":0,"drop":0}')
    assert r.values["temp_c"] is None
    with pytest.raises(ValueError):
        record.decode("n", b'{"v":2}')


def test_topic():
    assert record.device_of("gh/node01/r") == "node01"
    with pytest.raises(ValueError):
        record.device_of("gh/node01/status")


def test_tracker_names_every_missing_reading():
    t = gaps.Tracker()
    for s in [0, 1, 2, 5, 6, 6, 9]:
        t.add("n", 1, s, dropped=0)
    rep = t.report()["n/boot1"]
    assert rep["received"] == 6 and rep["duplicates"] == 1
    assert rep["missing"] == 4 and rep["unexplained"] == 4
    assert rep["missing_ranges"] == [(3, 4), (7, 8)]


def test_drops_reported_by_the_node_explain_gaps():
    t = gaps.Tracker()
    for s in range(12, 20):
        t.add("n", 1, s, dropped=12)
    assert t.report()["n/boot1"]["unexplained"] == 0


def test_boots_are_separate():
    t = gaps.Tracker()
    t.add("n", 1, 0, 0)
    t.add("n", 1, 1, 0)
    t.add("n", 2, 0, 0)
    rep = t.report()
    assert rep["n/boot1"]["missing"] == 0 and rep["n/boot2"]["missing"] == 0
