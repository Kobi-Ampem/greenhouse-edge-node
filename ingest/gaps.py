"""Accounting for every reading: duplicates out, every missing number named.

Each node numbers its readings (boot, seq): seq restarts at 0 on every boot. For each boot the
tracker knows which numbers arrived; anything between 0 and the highest seen that did not is
missing. Missing readings the node itself reported dropping (its buffer overflowed) are
explained; anything else is an unexplained gap, which is what this project must never have.
"""
from collections import defaultdict
from dataclasses import dataclass, field


@dataclass
class BootLog:
    seen: set = field(default_factory=set)
    duplicates: int = 0
    max_dropped: int = 0     # highest drop count the node reported this boot

    def report(self) -> dict:
        top = max(self.seen) if self.seen else -1
        missing = sorted(set(range(top + 1)) - self.seen)
        explained = min(len(missing), self.max_dropped)
        return {"received": len(self.seen), "duplicates": self.duplicates, "missing": len(missing),
                "explained_by_node_drops": explained, "unexplained": len(missing) - explained,
                "missing_ranges": ranges(missing)}


def ranges(nums: list[int]) -> list[tuple[int, int]]:
    out = []
    for n in nums:
        if out and out[-1][1] == n - 1:
            out[-1] = (out[-1][0], n)
        else:
            out.append((n, n))
    return out


class Tracker:
    def __init__(self):
        self.boots = defaultdict(BootLog)   # (device, boot) -> BootLog

    def add(self, device: str, boot: int, seq: int, dropped: int) -> bool:
        """Records a reading; returns False if it is a duplicate (already stored)."""
        log = self.boots[(device, boot)]
        log.max_dropped = max(log.max_dropped, dropped)
        if seq in log.seen:
            log.duplicates += 1
            return False
        log.seen.add(seq)
        return True

    def report(self) -> dict:
        return {f"{d}/boot{b}": log.report() for (d, b), log in sorted(self.boots.items())}
