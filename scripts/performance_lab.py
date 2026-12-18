"""Rendered UE 5.8 driving benchmarks. Windows editor, Python 3.9+, no packages."""
import argparse
import csv
from datetime import datetime
import hashlib
from html import escape
import json
import math
import os
import re
from pathlib import Path
import shutil
from statistics import fmean, median
import subprocess
import uuid

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "unreal/CarSim"
CASES = {"rally": "rally", "hill": "hill_climb", "morton": "rally_stage",
         "surface": "surfacecross", "garage": "perf_garage"}
LABELS = {"rally": "Mini Rally", "hill": "Mount Washington", "morton": "Morton Cutoff",
          "surface": "Surface Lab", "garage": "Garage"}
TIMERS = ("game_ms", "render_ms", "gpu_ms", "vehicle_ms")
PROTOCOL = "rendered-60hz-v1"


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def metrics(rows):
    times = sorted(row["frame_ms"] for row in rows)
    n = len(times)
    require(n >= 100 and times[0] > 0, "Too few frames or invalid wall time")
    require(all(math.isfinite(row[k]) and row[k] >= 0 for row in rows
                for k in ("frame_ms", "telemetry_ms", *TIMERS)), "Non-finite or negative time")
    result = {"fps": 1000 / fmean(times), "low": 1000 / fmean(times[-math.ceil(n / 100):]),
              "mean_ms": fmean(times), "p99_ms": times[math.ceil(.99 * n) - 1],
              "max_ms": times[-1], "spikes": sum(t > 1000 / 30 for t in times)}
    result["log_max_ms"] = max(row["telemetry_ms"] for row in rows)
    result["log_spikes"] = sum(row["frame_ms"] > 1000 / 30 and row["telemetry_ms"] > row["frame_ms"] / 2
                               for row in rows)
    for key in TIMERS:
        samples = [row[key] for row in rows]
        # Zero vehicle work on a paused frame is real. UE returns zero when
        # a thread or GPU timer is unavailable. Never fill gaps with estimates.
        result[key] = fmean(samples) if (any(samples) if key == "vehicle_ms" else all(samples)) else None
    return result


def check_recording(folder):
    """Verify the editor finished the recording after the last measured tick."""
    log = (folder / "Saved/Logs/CarSim.log").read_text(encoding="utf-8-sig", errors="replace")
    match = re.search(r"Recording drained: writes=(\d+) game_thread=(\d+) driver=(\d+) physics=(\d+) setup=(\d+)", log)
    require(match and "Incomplete telemetry" not in log, f"Missing or incomplete recording in {folder}")
    writes, main, driver, physics, setup = map(int, match.groups())
    require(writes and not main, f"Unexpected game-thread recording work in {folder}")
    files = list((folder / "Saved/Telemetry").glob("*.csv.setups.jsonl"))
    require(len(files) == 1 and driver and setup, "Missing or ambiguous session")
    session = files[0].with_suffix("").with_suffix("")
    for suffix, count in (("", driver), (".physics.csv", physics), (".setups.jsonl", setup)):
        path = Path(str(session) + suffix)
        require((path.stat().st_size if path.exists() else 0) == count, f"Recording size mismatch in {path}")
    return writes


def capture(folder, case, distance, assets):
    outcome = read(folder / "result.json")
    require(outcome.get("passed") is True and outcome["test"] == CASES[case], f"Failed {case} in {folder}")
    data = folder / "Saved/Tests"
    info = read(data / "performance.json")
    require(info["warmup"] == 60 and math.isclose(info["step_s"], 1 / 60, abs_tol=1e-7)
            and (info["width"], info["height"]) == (1280, 720)
            and info["rhi"].lower() not in ("", "null", "nullrhi"), "Unexpected render settings or clock")
    if case == "rally":
        require(info["wear"] and outcome["lap_s"] > 0 and outcome["opening_print_after_lap"] > .1,
                "Missing lap or road wear")
    if case == "hill":
        require(info["route"] == "maineracing.mount-washington/summit-ascent", "Wrong hill route")
    if case == "morton":
        require("morton-cutoff" in info["route"] and outcome["trees"] > 0, "Wrong stage or missing trees")
    if case in ("hill", "morton") and distance:
        require(outcome.get("distance_m", 0) >= distance, "Route ended early")
    with (data / "frames.csv").open(encoding="utf-8-sig", newline="") as stream:
        rows = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(stream)]
    require(len(rows) == info["frames"], "Truncated frame capture")
    values = metrics(rows)
    for key in ("startup_s", "entry_ms", "peak_mib"):
        require(math.isfinite(info[key]) and info[key] > 0, f"Invalid {key}")
        values[key] = info[key]
    conditions = {k: info[k] for k in ("cpu", "gpu", "engine", "width", "height", "rhi", "setup", "route", "wear")}
    conditions.update(assets=assets, distance_m=distance if case in ("hill", "morton") else None)
    # Preserve short hitches even on a full stage. Keep the complete trace in CSV.
    stride = math.ceil(len(rows) / 200)
    peaks = [max(r["frame_ms"] for r in rows[i:i + stride]) for i in range(0, len(rows), stride)]
    return {"settings": conditions, "frames": len(rows), "metrics": values, "folder": folder.name,
            "stride": stride, "peaks": peaks}


def fingerprint(paths):
    digest = hashlib.sha256()
    for path in sorted(paths):
        name = path.relative_to(PROJECT).as_posix() if PROJECT in path.parents else path.name
        digest.update(name.encode() + b"\0")
        digest.update(path.stat().st_size.to_bytes(8, "little"))
        with path.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
    return digest.hexdigest()


def launch(exe, folder, stage_dir, case, distance):
    folder.mkdir()
    cmd = [str(exe), str(PROJECT / "CarSim.uproject"), "-game", "-unattended", "-nosplash",
           "-nosound", "-NoLiveCoding", "-RenderOffscreen", "-windowed", "-ResX=1280", "-ResY=720",
           "-UseFixedTimeStep", "-FPS=60", "-FixedSeed", "-NoVSync", "-CarPerformance",
           f"-CarPerfDistance={distance}", f"-CarTest={CASES[case]}", f"-UserDir={folder}",
           f"-CarReportPath={folder / 'result.json'}", f"-RallyStageDir={stage_dir}"]
    hidden = subprocess.STARTUPINFO()
    hidden.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    hidden.wShowWindow = subprocess.SW_HIDE
    subprocess.run(cmd, startupinfo=hidden, creationflags=subprocess.CREATE_NO_WINDOW,
                   stdin=subprocess.DEVNULL, timeout=1800, check=True)


def run(args):
    engine = Path(os.environ.get("UE_ENGINE_ROOT") or "C:/Program Files/Epic Games/UE_5.8")
    exe = (engine / "Engine/Binaries/Win64/UnrealEditor.exe").resolve(strict=True)
    module = (PROJECT / "Binaries/Win64/UnrealEditor-CarSim.dll").resolve(strict=True)
    folder = ROOT / "builds/performance" / (datetime.now().strftime("%Y%m%d-%H%M%S-") + uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    print(folder, flush=True)
    stage_dir = folder / "stages"
    stage_dir.mkdir()
    if "morton" in args.scenarios:
        require(args.stage.is_file() and args.stage.suffix.lower() == ".mrstage",
                "Install Morton Cutoff, specify --stage or omit morton with --scenarios")
        shutil.copyfile(args.stage, stage_dir / "morton.mrstage")
    assets = fingerprint(p for base in ("Config", "Content") for p in (PROJECT / base).rglob("*") if p.is_file())
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    dirty = bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT))
    report = {"protocol": PROTOCOL, "revision": revision, "dirty": dirty,
              "module": fingerprint([module]), "cases": {}}
    for repeat in range(args.repeat):
        for case in args.scenarios:
            target = folder / f"{case}-{repeat + 1}"
            print(f"Running {target.name}", flush=True)
            stage = stage_dir if case == "morton" else folder / "EmptyStages"
            launch(exe, target, stage, case, args.distance)
            run_assets = assets + (fingerprint(stage.glob("*.mrstage")) if case == "morton" else "")
            trial = capture(target, case, args.distance, run_assets)
            trial["background_writes"] = check_recording(target)
            print(f"{trial['frames']} frames, {trial['metrics']['fps']:.1f} FPS", flush=True)
            report["cases"].setdefault(case, []).append(trial)
    require(fingerprint([module]) == report["module"], "Editor module changed during run")
    return folder, report


COLUMNS = {"fps": "FPS", "low": "1% low", "mean_ms": "Frame", "p99_ms": "P99", "max_ms": "Worst",
           "spikes": ">33.3 ms", "game_ms": "Game", "render_ms": "Render", "gpu_ms": "GPU",
           "vehicle_ms": "Vehicle", "log_max_ms": "Log max", "peak_mib": "MiB", "startup_s": "Boot (s)", "entry_ms": "Entry"}


def summarize(trials):
    require(all(t["settings"] == trials[0]["settings"] for t in trials), "Conditions changed between repeats")
    result = {}
    for key in COLUMNS:
        values = [t["metrics"].get(key) for t in trials]
        result[key] = None if None in values else median(values)
    return result


def compare(report, baseline, limit):
    require(baseline["protocol"] == report["protocol"], "Benchmark protocol changed")
    deltas, failures = {}, []
    for case, trials in report["cases"].items():
        prior = baseline["cases"].get(case)
        require(prior and trials[0]["settings"] == prior[0]["settings"], f"Missing or unmatched baseline for {case}")
        current, old = summarize(trials), summarize(prior)
        deltas[case] = {key: (current[key] / old[key] - 1) * 100
                        for key in COLUMNS if old[key] and current[key] is not None}
        for key in ("mean_ms", "p99_ms"):
            if limit is not None and deltas[case][key] > limit:
                failures.append(f"{case} {key} increased {deltas[case][key]:.1f}%")
    return deltas, failures


def chart(trial):
    peaks, stride = trial["peaks"], trial["stride"]
    bars = []
    for i, value in enumerate(peaks):
        begin = i * stride + 1
        end = min(begin + stride - 1, trial["frames"])
        height = min(value, 50)
        color = "#ffa280" if value > 1000 / 30 else "#76c9bd"
        bars.append(f'<rect x="{i * 5}" y="{50-height:.2f}" width="4" height="{height:.2f}" fill="{color}">'
                    f'<title>Frames {begin}–{end} · {value:.2f} ms</title></rect>')
    values = trial["metrics"]
    return (f'<figure><figcaption>{trial["folder"]} · worst {max(peaks):.2f} ms · '
            f'game-thread logging took over half the frame in {values["log_spikes"]} of '
            f'{values["spikes"]} spikes</figcaption>'
            f'<svg viewBox="0 0 {len(peaks) * 5} 50" preserveAspectRatio="none" role="img" '
            f'aria-label="Frame time peaks in milliseconds">{"".join(bars)}'
            '<path d="M0 33.333H1000 M0 16.667H1000" stroke="#fff" stroke-width=".5" '
            'stroke-dasharray="3 3" opacity=".7"/></svg></figure>')


def render(report):
    def row(label, values, changes=None):
        cells = []
        for key in COLUMNS:
            value = values[key]
            cell = "—" if value is None else f"{value:.{3 if key in ('vehicle_ms', 'log_max_ms') else 2}f}"
            if changes and key in changes:
                delta = changes[key]
                good = delta >= 0 if key in ("fps", "low") else delta <= 0
                cell += f'<small class="{"gain" if good else "loss"}">{delta:+.1f}%</small>'
            cells.append(f"<td>{cell}</td>")
        return f'<tr><th>{label}</th>{"".join(cells)}</tr>'

    header = "<tr><th>Scenario</th>" + "".join(f"<th>{escape(v)}</th>" for v in COLUMNS.values()) + "</tr>"
    summary, detail, plots = [], [], []
    for case, trials in report["cases"].items():
        settings = trials[0]["settings"]
        name = LABELS[case]
        if case in ("hill", "morton"):
            name += f' · {settings["distance_m"]} m' if settings["distance_m"] else " · full"
        summary.append(row(name, summarize(trials), report.get("changes", {}).get(case)))
        for t in trials:
            label = f'<a href="{t["folder"]}/Saved/Tests/frames.csv">{t["folder"]}</a> · {t["frames"]} frames'
            detail.append(row(label, t["metrics"]))
            plots.append(chart(t))
    info = next(iter(report["cases"].values()))[0]["settings"]
    machine = " · ".join(escape(info[k]) for k in ("cpu", "gpu", "rhi", "engine"))
    reference = escape(report.get("baseline", "No comparison selected"))
    warnings = " · ".join(escape(f) for f in report.get("regressions", []))
    return f"""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>CarSim Performance Lab</title>
<style>
body{{background:#101c24;color:#ebf2f1;font:15px/1.55 system-ui;margin:4vw}}
h1{{font-size:2.3rem;margin:0}} h2{{margin:2em 0 .5em}} p{{color:#b8c9cf}}
section{{overflow:auto}} table{{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}}
th,td{{padding:.7rem .6rem;text-align:right;border-bottom:1px solid #35505b;white-space:nowrap}}
th:first-child{{text-align:left;position:sticky;left:0;background:#162832}}
tr:first-child th{{color:#8fb7c6}} small{{display:block}} .gain,a{{color:#6fe6c0}} .loss{{color:#ffa280}}
figure{{margin:1.2em 0}} svg{{width:100%;height:90px;background:#162832;display:block;margin-top:.4em}}
</style><main><h1>CarSim Performance Lab</h1>
<p>{machine}<br>1280 × 720 offscreen · 60 Hz simulation · audio off · {report['revision'][:10]}{' + local edits' if report['dirty'] else ''}</p>
<h2>Median by scenario</h2>
<p>Wall-clock throughput after 60 warm-up frames. Times in ms unless labeled. A dash means unavailable.</p>
<p>Baseline · {reference}</p><strong class="loss">{warnings}</strong>
<section><table>{header}{''.join(summary)}</table></section>
<h2>Frame times</h2><p>Hover over a bar for its frame range and peak time.
The dashed lines mark 16.7 and 33.3 ms. Orange marks spikes. Heights stop at 50 ms.</p>
{''.join(plots)}
<h2>Individual runs</h2><p>Open a run to inspect its raw frame timings.</p>
<section><table>{header}{''.join(detail)}</table></section>
<p>1% low is the reciprocal of the mean duration of the slowest 1% of frames.
Game, render, GPU and vehicle timings overlap. Vehicle measures Chaos vehicle ticks.
Log max measures game-thread time submitting telemetry. Earlier synchronous builds measured file I/O instead.
The wall-clock columns use the same timer across both builds.
MiB is sampled peak process memory. Entry measures the first scenario tick interval.</p></main></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scenarios", choices=CASES, nargs="+", default=list(CASES))
    parser.add_argument("--stage", type=Path, default=Path.home() / "MaineRacing/Stages/nefr-2021-morton-cutoff.mrstage")
    parser.add_argument("--distance", type=int, default=300, help="Hill and Morton metres, 0 for full routes")
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--baseline", type=Path, help="Prior batch directory")
    parser.add_argument("--max-regression-pct", type=float, help="Fail on slower mean or p99 wall frame time")
    args = parser.parse_args()
    if args.repeat < 1 or args.distance < 0 or len(set(args.scenarios)) != len(args.scenarios):
        parser.error("Choose a positive repeat count, a nonnegative distance and distinct scenarios")
    limit = args.max_regression_pct
    if limit is not None and (not args.baseline or not math.isfinite(limit) or limit < 0):
        parser.error("A nonnegative regression threshold requires --baseline")
    baseline = read(args.baseline / "summary.json") if args.baseline else None
    folder, report = run(args)
    if baseline is not None:
        report["baseline"] = args.baseline.name
        try:
            report["changes"], report["regressions"] = compare(report, baseline, limit)
        except (KeyError, ValueError, TypeError) as error:
            report["regressions"] = [f"Comparison rejected · {error}"]
    (folder / "summary.json").write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
    (folder / "index.html").write_text(render(report), encoding="utf-8")
    print(folder / "index.html")
    if report.get("regressions"):
        raise SystemExit("\n".join(report["regressions"]))


if __name__ == "__main__":
    main()
