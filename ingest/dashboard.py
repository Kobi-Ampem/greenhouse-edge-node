"""A one-file dashboard: reads a device's series from tsdbd and writes self-contained HTML with
inline SVG charts (no scripts, no external files), for a phone or a laptop.

python -m ingest.dashboard --tsdbd /path/tsdb.sock --device node01 --from-ms A --to-ms B -o out.html
"""
import argparse
import html
from datetime import datetime, timezone

from ingest.store import TsdbStore

CHARTS = [("temp_c", "Temperature (C)", "#c0392b"), ("humidity_pct", "Humidity (%)", "#2471a3"),
          ("tank_level_mm", "Tank level (mm)", "#117a65"), ("state", "State (0 ok, 1 warning, 2 critical)", "#7d3c98")]


def svg(points, colour, width=720, height=140):
    if not points:
        return "<p>No data.</p>"
    t0, t1 = points[0][0], points[-1][0]
    vs = [v for _, v in points]
    lo, hi = min(vs), max(vs)
    if hi == lo:
        hi = lo + 1
    pad = 28
    def x(t): return pad + (t - t0) / max(1, t1 - t0) * (width - 2 * pad)
    def y(v): return height - pad / 2 - (v - lo) / (hi - lo) * (height - pad)
    path = " ".join(f"{'M' if i == 0 else 'L'}{x(t):.1f},{y(v):.1f}" for i, (t, v) in enumerate(points))
    return (f'<svg viewBox="0 0 {width} {height}" role="img" style="width:100%;height:auto">'
            f'<text x="2" y="12" font-size="11">{hi:g}</text><text x="2" y="{height - 4}" font-size="11">{lo:g}</text>'
            f'<path d="{path}" fill="none" stroke="{colour}" stroke-width="1.5"/></svg>')


def thin(points, n=1500):
    step = max(1, len(points) // n)
    return points[::step]


def render(store, device, from_ms, to_ms) -> str:
    when = lambda ms: datetime.fromtimestamp(ms / 1000, timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
    parts = [f"<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
             f"<title>{html.escape(device)} greenhouse</title><style>body{{font-family:sans-serif;margin:16px;max-width:760px}}"
             f"h2{{font-size:15px;margin:18px 0 4px}}</style></head><body>"
             f"<h1>{html.escape(device)}</h1><p>{when(from_ms)} to {when(to_ms)}</p>"]
    for field, title, colour in CHARTS:
        pts = store.query(f"{device}.{field}", from_ms, to_ms)
        last = f" (latest {pts[-1][1]:g})" if pts else ""
        parts.append(f"<h2>{title}{last}</h2>{svg(thin(pts), colour)}")
    parts.append("</body></html>")
    return "".join(parts)


def main():
    p = argparse.ArgumentParser(prog="ingest.dashboard")
    p.add_argument("--tsdbd", required=True)
    p.add_argument("--device", default="node01")
    p.add_argument("--from-ms", type=int, required=True)
    p.add_argument("--to-ms", type=int, required=True)
    p.add_argument("-o", "--out", default="dashboard.html")
    a = p.parse_args()
    store = TsdbStore(a.tsdbd)
    with open(a.out, "w") as f:
        f.write(render(store, a.device, a.from_ms, a.to_ms))
    store.close()
    print(a.out)


if __name__ == "__main__":
    main()
