"""Compare two audited Win64 driving-suite directories, retaining each original capture."""
import argparse
from collections import Counter
import math
from pathlib import Path
from statistics import fmean

from cornering import read_csv, require
from driving_suite import HZ, WHEELS, label, matrix, total, write_csv


def indexed(root, file, keys):
    data = list(read_csv(root / file))
    index = {tuple(r[k] for k in keys.split()): r for r in data}
    require(len(index) == len(data) > 0, f"Missing or duplicate rows in {root / file}")
    return index


def pair(before, after, file, keys):
    a, b = [indexed(p, file, keys) for p in (before, after)]
    require(a.keys() == b.keys(), f"Unmatched conditions in {file}")
    return a, b


def waveform(root, side):
    raw, = (root / f"crest-{side}-1/Saved/Telemetry").glob("*.csv.physics.csv")
    rows = list(read_csv(raw))
    start = next(i for i, r in enumerate(rows) if r["marker"] == "1")
    air = [total(r, "trace_hit") == 0 for r in rows]
    off = next(i for i in range(start, len(rows)-11) if all(air[i:i+12]))
    touch = next(i for i in range(off, len(rows)) if not air[i])
    values = rows[touch:touch+3*HZ+1]
    return [[sum(float(r[w+"_tire_load_N"]) for w in WHEELS)/1000 for r in values],
            [float(r["yaw_rate_deg_s"]) for r in values],
            [fmean(float(r["vertical_g"]) for r in rows[i-5:i+1]) for i in range(touch, touch+len(values))]]


def plot(series, title, bounds):
    lo, hi = bounds
    def y(n):
        return 25+104*(hi-n)/(hi-lo)
    svg = [f'<svg viewBox="0 0 490 158" role="img" aria-label="{title}"><text x="49" y="14">{title}</text>']
    for t in range(4):
        x = 49+140*t
        svg.append(f'<path d="M{x} 22V129" stroke="#d2dbdf"/><text x="{x}" y="148" text-anchor="middle">{t}s</text>')
    for n in (lo, hi):
        svg.append(f'<text text-anchor="end" x="41" y="{y(n)+4}">{n:.1f}</text>')
    svg.append(f'<path d="M49 {y(0)}h420" stroke="#94aaa7"/>')
    for points, color in zip(series, ("#b34e29", "#007965")):
        coords = " ".join(f"{49+i*140/HZ:.2f},{y(v):.2f}" for i,v in enumerate(points))
        svg.append(f'<polyline points="{coords}" stroke="{color}" stroke-width="2" fill="none"/>')
    return "".join(svg) + "</svg>"


def compare(before, after):
    traces, new = pair(before, after, "traces.csv", "case")
    require(set(traces) == {(label(*j),) for j in matrix()}, "Incomplete test matrix")
    counts, matches = Counter(), Counter()
    for k, r in traces.items():
        case = k[0].split("-")[0]
        counts[case] += 1
        matches[case] += r["solver_sha256"] == new[k]["solver_sha256"]
    old, current = pair(before, after, "circles.csv", "target_kmh turn repeat")
    same_laps = sum(all(r[k] == current[key][k] for k in ("accepted", "samples_md5", "status"))
                    for key, r in old.items())
    a, b = pair(before, after, "driving.csv", "case direction variant pass metric")
    delta = []
    for key, r in a.items():
        first, second = r["median"], b[key]["median"]
        change = round(float(second)-float(first), 5) if first and second else ""
        delta.append([*key, first, second, change, r["range"], b[key]["range"]])
    write_csv(after / "comparison.csv",
              "case direction variant pass metric before after change range_before range_after".split(), delta)
    html = ["""<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vehicle Lab · Suspension comparison</title>
<style>
*{box-sizing:border-box}body{max-width:1100px;margin:auto;padding:3vw;background:#f6f6f2;color:#173533;
font:16px/1.5 system-ui,sans-serif;font-variant-numeric:tabular-nums}h1{line-height:1.1;font-size:clamp(30px,4vw,48px)}
small{letter-spacing:.12em;font-weight:700}header{padding-top:16px;border-top:6px solid #007965}
article,details{background:white;border:1px solid #d2dbdf;border-radius:10px;padding:16px;overflow:auto}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(360px,100%),1fr));gap:15px}
svg{width:100%;font-size:13px;display:block;margin-top:12px}table{border-collapse:collapse;width:100%;white-space:nowrap}
th,td{text-align:right;padding:7px;border-bottom:1px solid #e4eae7;font-size:14px}td:first-child,th:first-child{text-align:left}
td:nth-child(2),.prior{color:#b34e29}td:nth-child(3),.current,a{color:#007965}summary{cursor:pointer;font-weight:bold}
h2{margin:28px 0 10px}p{color:#47605b}strong{font-size:19px}</style>
<header><small>VEHICLE LAB &nbsp; / &nbsp; 670 HP &nbsp; / &nbsp; 120 HZ</small><h1>Landing recovery</h1></header>
<p><b class="prior">Before</b> &nbsp; / &nbsp; <b class="current">After</b> &nbsp; · &nbsp; Three-run medians on the same jump lane.
Plots show the first repeat from front touchdown. Both directions share the same scales.</p><div class="grid">"""]
    waves = [[waveform(p, side) for p in (before, after)] for side in ("right", "left")]
    units = ["Total tire load · kN", "Yaw rate · °/s", "Vertical acceleration · g, 50 ms trailing mean"]
    bounds = []
    for i in range(3):
        v = [n for sides in waves for series in sides for n in series[i]]
        bounds.append((min(0, math.floor(min(v))), max(1, math.ceil(max(v)))))
    for direction, data in zip(("forward", "reverse"), waves):
        html.append(f"<article><strong>{direction.title()}</strong><table><tr><th>Metric</th><th>Before</th><th>After</th></tr>")
        for key, title, scale in [("air_s", "Flight · s", 1), ("settle_s", "Recovery · s", 1),
                                  ("end_yaw_deg", "Heading change · °", 1), ("lateral_m", "Lateral drift · m", 1),
                                  ("vertical_50ms_g", "Peak 50 ms · g", 1), ("peak_load_N", "Peak tire sum · kN", 1000),
                                  ("peak_corner_N", "Peak single tire · kN", 1000)]:
            html.append(f"<tr><td>{title}</td>")
            for group in (a, b):
                entry = group["crest", direction, "test", "1", key]["median"]
                html.append(f"<td>{float(entry)/scale:.2f}</td>" if entry else "<td>Unsettled</td>")
            html.append("</tr>")
        html.append("</table>")
        for i, title in enumerate(units):
            html.append(plot([series[i] for series in data], title, bounds[i]))
        html.append("</article>")
    html.append(f"</div><p>Tire loads exclude chassis collision impulses. Vertical acceleration includes their effect. "
                "The reverse approach crosses a different ramp profile.</p><h2>Full suite</h2>"
                f"<p>{sum(matches.values())} of {sum(counts.values())} solver traces were byte-identical. "
                f"{same_laps} of {len(old)} skidpad outcomes and lap digests matched.</p>"
                "<article><table><tr><th>Maneuver</th><th>Runs</th><th>Identical traces</th><th>Changed</th></tr>")
    for case, title in zip(("circle","slalom","trail","lift","split","crest","exit","gravel"),
                           ("Skidpad","Slalom","Trail braking","Lift-off","Split braking","Crest","Powered exit","Gravel")):
        html.append(f"<tr><td>{title}</td><td>{counts[case]}</td><td>{matches[case]}</td><td>{counts[case]-matches[case]}</td></tr>")
    html.append('</table></article><p><a href="comparison.csv">All metric changes</a> · '
                '<a href="report.html">Current runs and controls</a></p></html>')
    (after / "comparison.html").write_text("\n".join(html), encoding="utf-8")
    print("Matched solver hashes", dict(matches), "matched laps", same_laps)
    print(after / "comparison.html")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    compare(args.before.resolve(), args.after.resolve())
