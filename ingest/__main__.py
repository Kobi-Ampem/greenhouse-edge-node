"""python -m ingest --broker 127.0.0.1:1883 [--tsdbd /path/to/tsdb.sock]

Receives every node's readings, stores them in tsdb-crashsafe (if --tsdbd is given), prints an
alert line per new problem, and on Ctrl-C a report of every missing reading.
"""
import argparse
import json
import signal
import threading

from ingest.detect import Alerts
from ingest.store import TsdbStore
from ingest.subscriber import Ingestor


def main():
    p = argparse.ArgumentParser(prog="ingest")
    p.add_argument("--broker", default="127.0.0.1:1883")
    p.add_argument("--tsdbd", help="tsdbd's Unix socket")
    a = p.parse_args()
    host, port = a.broker.rsplit(":", 1)
    store = TsdbStore(a.tsdbd) if a.tsdbd else None
    alerts = Alerts()
    lock = threading.Lock()

    def sink(r):
        with lock:
            if store:
                store.write(r)
            for text in alerts.update(r):
                print(json.dumps({"device": r.device, "boot": r.boot, "seq": r.seq, "epoch_ms": r.epoch_ms,
                                  "alert": text}), flush=True)

    ing = Ingestor(host, int(port), sink=sink)
    ing.start()
    stop = threading.Event()
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    stop.wait()
    ing.stop()
    if store:
        store.close()
    print(json.dumps({"report": ing.report()}, default=list), flush=True)


if __name__ == "__main__":
    main()
