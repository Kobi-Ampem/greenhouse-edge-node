"""The Wokwi circuit must wire every pin the firmware uses, to the part the firmware expects."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def test_diagram_matches_the_firmware_pins():
    board = (ROOT / "firmware/src/board.hpp").read_text()
    pins = {name: int(num) for name, num in re.findall(r"constexpr uint8_t (k\w+) = (\d+);", board)}
    pins.update({n: int(v) for n, v in re.findall(r"(kGreen|kYellow|kRed) = (\d+)", board)})
    d = json.loads((ROOT / "firmware/diagram.json").read_text())
    wired = {}
    for a, b, *_ in d["connections"]:
        for x, y in ((a, b), (b, a)):
            if x.startswith("esp:") and x[4:].isdigit():
                wired[int(x[4:])] = y
    want = {"kDht": "dht:SDA", "kTrig": "tank:TRIG", "kEcho": "tank:ECHO", "kLight": "light:AO",
            "kFanRelay": "fan:IN", "kPumpRelay": "pump:IN", "kGreen": "green:A", "kYellow": "yellow:A",
            "kRed": "red:A", "kBuzzer": "buzzer:2"}
    for const, part_pin in want.items():
        assert wired.get(pins[const]) == part_pin, f"{const} (GPIO {pins[const]}) should go to {part_pin}"
    ids = {p["id"] for p in d["parts"]}
    for a, b, *_ in d["connections"]:
        for end in (a, b):
            if not end.startswith("$"):
                assert end.split(":")[0] in ids, end
