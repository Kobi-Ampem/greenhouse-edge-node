"""node-sim (the C++ core) -> MQTT broker -> ingestor, with a network outage."""
import time

from conftest import run_node
from ingest.subscriber import Ingestor


def wait_for(cond, seconds=30):
    deadline = time.time() + seconds
    while time.time() < deadline and not cond():
        time.sleep(0.05)


def test_ten_minute_outage_loses_nothing(broker):
    got = []
    ing = Ingestor("127.0.0.1", broker, sink=got.append)
    ing.start()
    time.sleep(0.3)
    # 30 simulated minutes, network down from minute 10 to minute 20.
    node = run_node(broker, "--hours", "0.5", "--outage", "600:600")
    wait_for(lambda: len(got) >= 1800)
    ing.stop()
    rep = ing.report()["node01/boot1"]
    assert node["delivered"] == 1800 and node["dropped"] == 0 and node["outage_s"] == 600
    assert node["connects"] >= 2
    assert rep["received"] == 1800 and rep["missing"] == 0 and rep["unexplained"] == 0
    assert [r.seq for r in got] == list(range(1800)), "stored in order"


def test_outage_longer_than_the_buffer_is_explained_not_silent(broker):
    ing = Ingestor("127.0.0.1", broker)
    ing.start()
    time.sleep(0.3)
    # A 20-minute outage against a 12-minute buffer: readings must be dropped, and said so.
    node = run_node(broker, "--hours", "0.5", "--outage", "300:1200")
    assert node["dropped"] >= 480
    wait_for(lambda: ing.report().get("node01/boot1", {}).get("received", 0) >= 1800 - node["dropped"])
    ing.stop()
    rep = ing.report()["node01/boot1"]
    assert rep["missing"] == node["dropped"] and rep["unexplained"] == 0
