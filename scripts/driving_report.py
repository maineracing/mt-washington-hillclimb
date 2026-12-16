"""Self-contained local HTML report from the validated driving_suite capture."""
from html import escape
from statistics import median

from cornering import read_csv


def chart(root, direction):
    """Use repeat one only and align both axes at the first post-flight ray hit."""
    raw, = (root / f"crest-{direction}-1/Saved/Telemetry").glob("*.csv.physics.csv")
    rows = list(read_csv(raw))
    start = next(i for i, r in enumerate(rows) if r["marker"] == "1")
    def airborne(r):
        return all(r[w + "_trace_hit"] == "0" for w in ("FL", "FR", "RL", "RR"))
    off = next(i for i in range(start, len(rows)-12) if all(map(airborne, rows[i:i+12])))
    touch = next(i for i in range(off, len(rows)) if not airborne(rows[i]))
    series = rows[touch:touch+361]
    load = [(float(r["RL_tire_load_N"]) + float(r["RR_tire_load_N"])) / 1000 for r in series]
    yaw = [float(r["yaw_rate_deg_s"]) for r in series]
    svg = '<svg viewBox="0 0 500 290" role="img" aria-label="Rear tire load and yaw rate during landing">'
    for i in range(7):
        x = 54+70*i
        svg += f'<path d="M{x} 14V254" stroke="#d7ddd9"/><text x="{x}" y="274" text-anchor="middle">{i/2:g}</text>'
    for v, y, color, unit in [(load, 26, "#197268", "Rear load · kN"), (yaw, 156, "#aa4824", "Yaw · °/s")]:
        low, high = min(min(v), 0), max(max(v), .1)
        points = " ".join(f"{54+i*420/360:.1f},{y+96*(high-n)/(high-low):.1f}" for i, n in enumerate(v))
        zero = y+96*high/(high-low)
        svg += (f'<path d="M54 {zero}h420" stroke="#8a9a95"/>'
                f'<polyline fill="none" stroke="{color}" stroke-width="2" points="{points}"/>'
                f'<text x="45" y="{y+4}" text-anchor="end">{high:.1f}</text>'
                f'<text x="45" y="{y+99}" text-anchor="end">{low:.1f}</text>'
                f'<text x="55" y="{y-8}" fill="{color}" font-weight="bold">{unit}</text>')
    return svg + "</svg>"


def render(root, identical, conditions):
    metrics = list(read_csv(root / "driving.csv"))
    circles = list(read_csv(root / "circles.csv"))
    traces = list(read_csv(root / "traces.csv"))
    steps = sum(int(r["solver_steps"]) for r in traces)
    out = ["""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Vehicle Lab · Driving tests</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;max-width:1120px;background:#f6f6f2;color:#152e2c;
font:16px/1.5 system-ui,sans-serif;padding:3vw;font-variant-numeric:tabular-nums}
h1,h2,p{margin:.55em 0}h1{font-size:clamp(30px,4vw,49px);line-height:1.12;letter-spacing:-.04em}
h2{margin-top:1.5em;letter-spacing:-.025em}header{border-top:6px solid #197268;padding-top:1em}
small{font-weight:700;letter-spacing:.1em}p,footer{color:#49615d}article,details{background:white;
border:1px solid #d8dfd9;border-radius:8px;margin:10px 0;padding:14px;overflow:auto}
table{border-collapse:collapse;width:100%;white-space:nowrap;font-size:14px}td,th{padding:8px 10px;
text-align:right;border-bottom:1px solid #e8ebe7}th{color:#45625e;font-weight:600}
td:first-child,th:first-child{text-align:left}.warn{color:#913816;background:#fcece0;font-weight:650}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(340px,100%),1fr));gap:12px}
summary{cursor:pointer;font-weight:650}svg{display:block;width:100%;font-size:13px;margin-top:15px}
a{color:#16695f}footer{margin:24px 0;font-size:14px}</style>""",
           f"<header><small>VEHICLE LAB &nbsp; / &nbsp; 670 HP &nbsp; / &nbsp; WIN64</small>"
           f"<h1>Driving tests at 120 Hz</h1><p>{len(traces)} runs · {steps:,} solver samples · "
           f"{identical} of {conditions} conditions repeated byte for byte.</p></header>"]
    out.append("<h2>Cornering limit</h2><p>25 m radius. Each cell counts accepted laps out of three. "
               "Acceleration and steering use accepted laps only.</p><article><table><tr><th>Target km/h</th>"
               "<th>Left</th><th>Right</th><th>Median lateral g</th><th>Median front angle</th></tr>")
    for speed in sorted({int(r["target_kmh"]) for r in circles}):
        good = [r for r in circles if int(r["target_kmh"]) == speed and int(r["accepted"])]
        out.append(f"<tr><td>{speed}</td>")
        for side in ("left", "right"):
            count = sum(r["turn"] == side for r in good)
            style = ' class="warn"' if count < 3 else ""
            out.append(f"<td{style}>{count}/3</td>")
        for key, scale, unit in (("lap_ay_m_s2", 9.80665, " g"), ("lap_steer_deg", 1, "°")):
            number = f"{median(float(r[key]) for r in good)/scale:.3f}{unit}" if good else "—"
            out.append(f"<td>{number}</td>")
        out.append("</tr>")
    out.append("</table></article><h2>Landing recovery</h2><p>Seconds from first tire contact after flight. "
               "Repeat one in each direction. The ramp is asymmetric. Each chart uses its own scale.</p><div class=grid>")
    for side, title in (("right", "Forward"), ("left", "Reverse")):
        out.append(f"<article><strong>{title}</strong>{chart(root, side)}</article>")
    out.append("</div><h2>Maneuvers and controls</h2><p>Medians of three runs. Expand a maneuver to see "
               "each repeat and the full range. Gravel compares the third pass with wear on and off.</p>")

    for case, title, indicator, unit, reference in [
            ("slalom", "Slalom", "lag_ms", "Yaw delay · ms", ""),
            ("trail", "Trail braking", "min_rear_N", "Min rear load · N", "Coast"),
            ("lift", "Mid-corner lift", "yaw_200ms_dps", "Yaw at 200 ms · °/s", "Hold pedal"),
            ("split", "Split braking", "stop_m", "Stop · m", "All paved"),
            ("crest", "Crest and landing", "end_yaw_deg", "Heading change · °", ""),
            ("exit", "Powered exit", "rear_pct", "Rear torque · %", "Hold pedal"),
            ("gravel", "Gravel passes", "rms_path_cm", "RMS path error · cm", "Wear off")]:
        subset = [r for r in metrics if r["case"] == case]
        directions = sorted({r["direction"] for r in subset})
        def number(side, variant):
            r = next(r for r in subset if r["direction"] == side and r["metric"] == indicator
                     and r["variant"] == variant and r["pass"] == ("3" if case == "gravel" else "1"))
            return f"{float(r['median']):.3f}"
        label = " &nbsp; · &nbsp; ".join(
            f"{side} {number(side, 'test')}" + (f" ({reference} {number(side, 'control')})" if reference else "")
            for side in directions)
        out.append(f"<details><summary>{title} &nbsp; / &nbsp; {unit}<br>{label}</summary>"
                   "<table><tr><th>Metric</th><th>Direction</th><th>Variant</th><th>Pass</th>"
                   "<th>Run 1</th><th>Run 2</th><th>Run 3</th><th>Range</th></tr>")
        for r in sorted(subset, key=lambda r: (r["metric"], r["direction"], r["pass"], r["variant"])):
            fields = ("metric", "direction", "variant", "pass", "run1", "run2", "run3", "range")
            out.append("<tr>" + "".join(f"<td>{escape(r[k])}</td>" for k in fields) + "</tr>")
        out.append("</table></details>")
    out.append('<footer>Local simulation results &nbsp; / &nbsp; <a href="circles.csv">Lap limits</a> · '
               '<a href="driving.csv">Maneuvers</a> · <a href="traces.csv">Trace checksums</a></footer></html>')
    (root / "report.html").write_text("\n".join(out), encoding="utf-8")
