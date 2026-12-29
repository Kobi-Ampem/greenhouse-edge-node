"""Receives readings over MQTT and passes each new one to a sink, exactly once."""
import threading

import paho.mqtt.client as mqtt

from ingest import gaps, record


class Ingestor:
    def __init__(self, host: str, port: int, sink=None, client_id: str = "gh-ingest"):
        self.tracker = gaps.Tracker()
        self.sink = sink or (lambda reading: None)
        self.received = 0
        self.errors = 0
        self._lock = threading.Lock()
        # A persistent session (clean_session=False) and QoS 1: if the ingestor restarts, the
        # broker keeps what arrived meanwhile.
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=client_id, clean_session=False)
        self.client.on_connect = lambda c, u, f, rc, p: c.subscribe("gh/+/r", qos=1)
        self.client.on_message = self._on_message
        self.client.connect(host, port, keepalive=30)

    def _on_message(self, client, userdata, msg):
        try:
            r = record.decode(record.device_of(msg.topic), msg.payload)
        except (ValueError, KeyError):
            with self._lock:
                self.errors += 1
            return
        with self._lock:
            self.received += 1
            new = self.tracker.add(r.device, r.boot, r.seq, r.dropped)
        if new:
            self.sink(r)

    def start(self):
        self.client.loop_start()

    def stop(self):
        self.client.loop_stop()
        self.client.disconnect()

    def report(self) -> dict:
        with self._lock:
            return self.tracker.report()
