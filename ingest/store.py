"""Writes readings to tsdb-crashsafe through its daemon, tsdbd (its docs/INTERFACE.md).

One PUT per value, then SYNC after every batch: a reading counts as stored only once SYNC has
answered OK, which is when tsdbd guarantees it survives a power cut. Series are
`<device>.<field>` with millisecond timestamps.
"""
import socket
import time

from ingest.record import FIELDS, Reading

SERIES = FIELDS + ("state",)


class TsdbStore:
    def __init__(self, socket_path: str, batch: int = 50, max_wait_s: float = 1.0):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(socket_path)
        self.file = self.sock.makefile("rwb", buffering=0)
        self.batch, self.max_wait_s = batch, max_wait_s
        self.pending = 0
        self.last_sync = time.monotonic()
        self.stored = 0          # readings acknowledged durable by tsdbd
        self.anchors = {}        # (device, boot) -> epoch_ms - uptime_ms, once the clock is known

    def _call(self, line: str) -> bytes:
        self.file.write(line.encode() + b"\n")
        reply = self.file.readline().strip()
        if not reply.startswith(b"OK"):
            raise IOError(f"tsdbd: {line!r} -> {reply!r}")
        return reply

    def timestamp(self, r: Reading) -> int:
        """Wall-clock time of the reading. Before the node's clock is set (epoch_ms 0), use the
        same boot's offset from uptime once known, else the arrival time."""
        key = (r.device, r.boot)
        if r.epoch_ms > 0:
            self.anchors[key] = r.epoch_ms - r.uptime_ms
            return r.epoch_ms
        if key in self.anchors:
            return self.anchors[key] + r.uptime_ms
        return int(time.time() * 1000)

    def write(self, r: Reading) -> None:
        ts = self.timestamp(r)
        for field in FIELDS:
            v = r.values[field]
            if v is not None:  # a failed read is a missing point, not a zero
                self._call(f"PUT {r.device}.{field} {ts} {v!r}")
        self._call(f"PUT {r.device}.state {ts} {r.state}")
        self.pending += 1
        if self.pending >= self.batch or time.monotonic() - self.last_sync >= self.max_wait_s:
            self.sync()

    def sync(self) -> None:
        if self.pending:
            self._call("SYNC")
            self.stored += self.pending
            self.pending = 0
        self.last_sync = time.monotonic()

    def query(self, series: str, from_ms: int, to_ms: int) -> list[tuple[int, float]]:
        self.file.write(f"QUERY {series} {from_ms} {to_ms}\n".encode())
        out = []
        while (line := self.file.readline().strip()) != b"END":
            ts, v = line.split()
            out.append((int(ts), float(v)))
        return out

    def close(self) -> None:
        self.sync()
        self.sock.close()
