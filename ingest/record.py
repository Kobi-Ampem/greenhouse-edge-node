"""The reading format sent by the node (core/include/gh/record.hpp), version 1."""
import json
from dataclasses import dataclass

FIELDS = ("temp_c", "humidity_pct", "tank_level_mm", "light_raw")


@dataclass(frozen=True)
class Reading:
    device: str
    boot: int
    seq: int
    uptime_ms: int
    epoch_ms: int           # 0 if the node's clock was not set yet
    values: dict            # field -> float, or None for a failed read
    state: int
    alarms: int
    fan: bool
    pump: bool
    dropped: int            # readings the node's buffer has dropped this boot


def decode(device: str, payload: bytes) -> Reading:
    d = json.loads(payload)
    if d.get("v") != 1:
        raise ValueError(f"unknown record version {d.get('v')!r}")
    return Reading(device=device, boot=d["b"], seq=d["s"], uptime_ms=d["u"], epoch_ms=d["t"],
                   values={f: d[f] for f in FIELDS}, state=d["state"], alarms=d["alarms"],
                   fan=bool(d["fan"]), pump=bool(d["pump"]), dropped=d["drop"])


def device_of(topic: str) -> str:
    """gh/<device>/r -> <device>"""
    parts = topic.split("/")
    if len(parts) != 3 or parts[0] != "gh" or parts[2] != "r":
        raise ValueError(f"not a reading topic: {topic}")
    return parts[1]
