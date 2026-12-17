"""Run and audit the Win64 race-car driving suite. Python 3.9+, standard library."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
from datetime import datetime
import hashlib
import json
import math
from pathlib import Path
from statistics import fmean, median
import subprocess

from cornering import COLUMNS, checked_steps, circle, forces, read_csv, require
from driving_report import render

HZ = 120
SPEEDS = (30, 40, 50, 55, 60, 62, 63, 64, 65, 66, 67, 70)
CASES = ("slalom", "trail", "lift", "split", "crest", "exit", "gravel")
PAIRED = ("trail", "lift", "split", "exit", "gravel")
WHEELS = ("FL", "FR", "RL", "RR")
REPEATS = 3


def matrix():
    for repeat in range(1, REPEATS + 1):
        for side in ("right", "left"):
            for case in CASES:
                for control in range(1 + (case in PAIRED)):
                    yield case, side, repeat, control, 0
            for speed in SPEEDS:
                yield "circle", side, repeat, 0, speed


def label(case, side, repeat, control, speed):
    if case == "circle":
        case = f"circle-{speed}"
    return f"{case}{'-control' if control else ''}-{side}-{repeat}"


def report(root, job):
    path = root / (label(*job) + ".json")
    run = json.loads(path.read_text(encoding="utf-8-sig"))
    case, side, _, control, speed = job
    if case == "circle":
        c = run["conditions"]
        require(run["test"] == "skidpad_race" and c["course"]["target_speed_kmh"] == speed
                and c["turn_sign"] == (1 if side == "right" else -1)
                and not c["post_lap_pedal"], f"Wrong skidpad settings in {path}")
    else:
        require(run["test"] == "suite_" + case and run["passed"]
                and run["protocol"] == "driving_suite_v1" and run["side"] == side
                and run["control"] == bool(control) and run["peak_torque_nm"] == 922
                and abs(run["rear_split"] - (.65 if case in ("gravel", "crest") else .55)) < 1e-5,
                f"Invalid {path}: {run.get('status')}")
    return run


def simulate(exe, root, name, options, hz=HZ):
    flags = [str(exe), "-UseFixedTimeStep", f"-FPS={hz}", "-nullrhi", "-nosound", "-unattended",
             "-nosplash", "-CarLogEveryFrame", f"-UserDir={root / name}",
             f"-CarReportPath={root / name}.json", f"-RallyStageDir={root / 'EmptyStages'}"]
    hidden = subprocess.STARTUPINFO()
    hidden.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    hidden.wShowWindow = subprocess.SW_HIDE
    proc = subprocess.run(flags + options, startupinfo=hidden, creationflags=subprocess.CREATE_NO_WINDOW,
                          timeout=240, stdin=subprocess.DEVNULL)
    return proc.returncode


def launch(exe, root, job):
    case, side, _, control, speed = job
    name = label(*job)
    flags = []
    if case == "circle":
        flags.extend(["-CarTest=skidpad_race", f"-CarCircleKmh={speed}", f"-CarSkidDirection={side}"])
    else:
        flags.extend([f"-CarTest=suite_{case}", f"-SuiteSide={side}"])
        if control:
            flags.append("-SuiteControl")
    code = simulate(exe, root, name, flags)
    run = report(root, job)
    require(code in ((0,) if run["passed"] else (0, 1)), f"Crash in {name}")
    print(name, run["status"], flush=True)


def capture(package, root, workers):
    exe = (package / "CarSim/Binaries/Win64/CarSim-Win64-Shipping.exe").resolve(strict=True)
    root.mkdir(parents=True)  # Never mix profiles or overwrite existing traces.
    (root / "executable.sha256").write_text(hashlib.sha256(exe.read_bytes()).hexdigest() + "\n")
    with ThreadPoolExecutor(max_workers=workers) as pool:
        list(pool.map(lambda job: launch(exe, root, job), matrix()))


def value(row, key):
    try:
        v = float(row[key])
    except (KeyError, TypeError, ValueError) as error:
        raise ValueError(f"Missing or invalid {key} at step {row.get('step')}") from error
    if not math.isfinite(v):
        raise ValueError(f"Invalid {key} at {row.get('time_s')} s")
    return v


def peak(rows, key):
    return max(abs(value(r, key)) for r in rows)


def mean(rows, key):
    return fmean(value(r, key) for r in rows)


def total(row, field, wheels=WHEELS):
    return sum(value(row, w + "_" + field) for w in wheels)


def duration(flags, hz=HZ):
    longest = n = 0
    for flag in flags:
        n = n + 1 if flag else 0
        longest = max(n, longest)
    return longest / hz


def marker_index(rows, marker):
    index = next((i for i, row in enumerate(rows) if row.get("marker") == marker), None)
    require(index is not None, f"Missing event marker {marker}")
    return index


def slalom(rows, sign):
    gates = []
    for i in range(6):
        x = 12 + 21*i
        hits = [r for r in rows if abs(value(r, "x_m") - x) <= .1]
        require(hits, "Missing slalom station")
        r = min(hits, key=lambda t: abs(value(t, "x_m") - x))
        gates.append(value(r, "y_m") * sign * (-1)**i)
    window = [r for r in rows if 0 <= value(r, "x_m") <= 130]
    # Measure response to actual road-wheel reversal, not driver decision time.
    lag = []
    for a, b in zip(window, window[1:]):
        angle = value(b, "road_steer_deg")
        if angle * value(a, "road_steer_deg") <= 0 and angle and 12 < value(b, "x_m") < 117:
            zero = next((r for r in window if int(r["step"]) >= int(b["step"])
                         and value(r, "yaw_rate_deg_s") * angle >= 0), None)
            if zero:
                lag.append((int(zero["step"]) - int(b["step"])) / HZ)
    require(lag, "No measurable slalom reversals")
    loads = []
    for row in window:
        load = total(row, "tire_load_N")
        require(load > 0 and math.isfinite(load), f"Invalid total slalom load at step {row.get('step')}")
        loads.append(total(row, "tire_load_N", ("FL", "RL")) / load)
    return dict(speed_kmh=3.6*mean(window, "speed_m_s"), gates=sum(y >= 1 for y in gates),
                min_offset_m=min(gates), max_error_m=max(abs(y - 1.8) for y in gates),
                peak_g=peak(window, "lat_g"), lag_ms=1000*median(lag), reversals=len(lag),
                min_left_pct=100*min(loads), max_left_pct=100*max(loads),
                min_load_N=min(value(r, w + "_tire_load_N") for r in window for w in WHEELS))


def split_brake(rows, sign, control):
    start = marker_index(rows, "1")
    window = rows[start:]
    a = window[0]
    require(start >= 50 and all(r[w+"_surface"] == "paved" for w in WHEELS
                                for r in rows[start-50:start-36]), "Missing paved approach")
    require(peak(window, "steer") < .001 and peak(window, "brake") > .95,
            "Invalid split braking inputs")
    pattern = tuple("gravel" if not control and w[1] == ("R" if sign > 0 else "L") else "paved"
                    for w in WHEELS)
    matches = [tuple(r[w + "_surface"] for w in WHEELS) == pattern for r in window]
    require(len(window) > 24 and all(matches[:24]) and all(
        abs(value(a, w+"_material_mu") - (.34 if material == "gravel" else .70)) < .001
        for w, material in zip(WHEELS, pattern)), "Expected surface split absent at brake onset")
    stop = next((r for r in window if abs(value(r, "speed_m_s")) < .30), None)
    require(stop is not None, "No stop recorded after split braking")
    return dict(speed_kmh=value(a, "speed_m_s")*3.6, stop_m=value(stop, "x_m")-value(a, "x_m"),
                stop_s=(int(stop["step"])-int(a["step"]))/HZ, offset_to_gravel_m=sign*value(stop, "y_m"),
                peak_yaw_dps=peak(window, "yaw_rate_deg_s"), end_yaw_deg=sign*value(stop, "yaw_deg"),
                split_s=0 if control else sum(matches)/HZ, abs_pct=100*fmean(any(r[w + "_abs"] == "1"
                                                           for w in WHEELS) for r in window))

def pedal(rows, driver, run, case, sign, control):
    trail = case == "trail"
    i = marker_index(rows, "1" if trail else "2")
    n = 288 if trail else 144
    win = rows[i:i+n]
    require(len(win) == n, "Pedal response cut short")
    start = int(win[0]["step"])
    frames = [r for r in driver if start <= int(r["physics_step"]) < start+n]
    require(len(frames) == n and sign*mean(win, "road_steer_deg") > .5, "Wrong corner direction")
    if trail:
        require(peak(frames, "throttle") == 0
                and abs(peak(frames, "brake") - (0 if control else .42)) < .001
                and value(frames[120], "brake") == 0, "Invalid brake taper")
        # Fixed 0.5–0.9 s comparison against coast, also count true overlap separately.
        combined = win[60:108]
    else:
        target = run["hold_pedal"] if control else (0 if case == "lift" else .85)
        prior = next((r for r in driver if int(r["physics_step"]) == start-1), None)
        require(prior is not None, "Missing driver frame before pedal step")
        require(.1 < run["hold_pedal"] < .4 and abs(value(prior, "throttle")
                - run["hold_pedal"]) < .001, "Invalid hold")
        require(all(abs(value(r, "throttle") - target) < .001 and value(r, "brake") == 0
                    for r in frames), "Pedal step missing")
        require(abs(value(frames[-1], "steer") - (0 if case == "exit" else sign*.55)) < .001,
                "Steering not held or unwound")
        combined = win[12:60]
    overlap = sum(value(r, "brake") > .05 and abs(value(r, "road_steer_deg")) > .5 for r in win)
    require(not trail or control or overlap >= 30, "No meaningful braking in turn")
    out = dict(speed_kmh=3.6*value(win[0], "speed_m_s"), end_kmh=3.6*value(win[-1], "speed_m_s"),
               peak_yaw_dps=peak(win, "yaw_rate_deg_s"), yaw_200ms_dps=sign*value(win[24], "yaw_rate_deg_s"),
               end_yaw_dps=sign*value(win[-1], "yaw_rate_deg_s"), peak_slip_deg=peak(win, "body_slip_deg"),
               rear_slip_deg=max(peak(win, w+"_slip_deg") for w in WHEELS[2:]),
               min_rear_N=min(total(r, "tire_load_N", WHEELS[2:]) for r in win),
               peak_g=peak(win, "lat_g"), peak_long_g=peak(win, "long_g"))
    if trail:
        out["overlap_s"] = overlap / HZ
    for axle in "FR":
        for key, v in zip(("x", "y", "use", "clip"), forces(combined, axle)):
            out[axle + "_" + key] = v
    if case == "exit":
        # Time integral of delivered positive torque, including shifts.
        torque = {w: sum(max(value(r, w+"_drive_Nm"), 0) for r in win) for w in WHEELS}
        delivered = sum(torque.values())
        require(delivered > 0 and math.isfinite(delivered), "Exit split unavailable without positive drive torque")
        out["rear_pct"] = 100*(torque["RL"] + torque["RR"])/delivered
        outside = "L" if sign > 0 else "R"
        out["outside_pct"] = 100*sum(torque[a+outside] for a in "FR")/delivered
        out["rear_diff_Nm"] = max(abs(value(r, "RL_drive_Nm")-value(r, "RR_drive_Nm")) for r in win)
        out["shift_gap_s"] = duration(total(r, "drive_Nm") < 1 for r in win)
    return out


def landing(rows, hz=HZ):
    start = marker_index(rows, "1")
    win = rows[start:]
    require(hz >= 20 and len(win) > hz//6, "Insufficient landing samples")
    require(peak(win, "steer") == 0 and peak(win[hz//6:], "throttle") == 0, "Unexpected input on ramp")
    flight, dwell, smooth = hz//10, hz//4, hz//20
    air = [total(r, "trace_hit") == 0 for r in win]
    takeoff = next((i for i in range(len(win)-flight+1) if all(air[i:i+flight])), None)
    require(takeoff is not None, "No sustained takeoff")
    touch = next((i for i in range(takeoff, len(win)) if not air[i]), None)
    require(touch is not None, "No touchdown after takeoff")
    after = win[touch:]
    require(len(after) >= smooth, "Insufficient samples after touchdown")
    loads = [total(r, "tire_load_N") for r in after]
    # Compare to the settled tail at speed. This is a recovery indicator,
    # not a replacement for the production bump benchmark.
    ref = median(loads[-hz//2:])
    require(ref > 0 and math.isfinite(ref), "Invalid landing reference load")
    settled = [total(r, "contact") == 4 and abs(load/ref - 1) <= .15
               and abs(value(r, "pitch_rate_deg_s")) < 5 and abs(value(r, "vertical_g")) < .2
               for r, load in zip(after, loads)]
    recovery = next((i for i in range(len(after)-dwell+1) if all(settled[i:i+dwell])), None)
    yaw = (value(after[-1], "yaw_deg") - value(win[0], "yaw_deg") + 180) % 360 - 180
    return dict(speed_kmh=3.6*value(win[0], "speed_m_s"), air_s=(touch-takeoff)/hz,
                pitch_at_touch_deg=value(after[0], "pitch_deg"), peak_load_N=max(loads),
                peak_corner_N=max(peak(after, w+"_tire_load_N") for w in WHEELS),
                vertical_g=peak(after, "vertical_g"),
                vertical_50ms_g=max(abs(mean(after[i:i+smooth], "vertical_g")) for i in range(len(after)-smooth+1)),
                rear_air_s=duration((total(r, "trace_hit", WHEELS[2:]) == 0 for r in after), hz),
                settle_s=recovery/hz if recovery is not None else "unsettled",
                peak_yaw_dps=peak(after, "yaw_rate_deg_s"), end_yaw_deg=yaw,
                lateral_m=value(after[-1], "y_m")-value(win[0], "y_m"))


def gravel(rows, driver, sign, control, lap):
    require(abs(float(driver[0]["route_m"]) - (2 if sign > 0 else 142)) < .5
            and abs(float(driver[-1]["route_m"]) - (142 if sign > 0 else 2)) < .5, "Short pass")
    # Same stations in both directions, after the approach and away from reset.
    frames = [r for r in driver if 40 <= value(r, "route_m") <= 102]
    index = {int(r["step"]): r for r in rows}
    win = [index[int(r["physics_step"])] for r in frames]
    touched = [(r, w) for r in win for w in WHEELS if r[w+"_contact"] == "1"]
    require(len(win) >= 540 and len(touched) >= .9*len(win)*4 and
            all(r[w+"_surface"] == "gravel" for r, w in touched), "Incomplete gravel section")
    def tires(key):
        return [value(r, w+"_"+key) for r, w in touched]
    wear = tires("wear_mm")
    require((max(wear) == 0) == (control or lap == 1), "Unexpected wear state")
    return dict(speed_kmh=3.6*mean(win, "speed_m_s"), wear_mm=fmean(wear), peak_wear_mm=max(wear),
                air_pct=100*(1-len(touched)/(len(win)*4)),
                road_grip=fmean(tires("road_grip")), mean_slip_deg=fmean(map(abs, tires("slip_deg"))),
                rms_path_cm=100*math.sqrt(fmean(value(r, "cross_track_m")**2 for r in frames)),
                peak_path_cm=100*peak(frames, "cross_track_m"), peak_g=peak(win, "lat_g"),
                rms_steer_deg=math.sqrt(fmean(value(r, "road_steer_deg")**2 for r in win)))


def check_trace(driver, physics, setup, case, control):
    loose = case in ("gravel", "crest")
    require(setup["active_car"] == "670 HP" and setup["peak_torque_nm"] == 922
            and setup["setup"]["parameters"]["mass_kg"] == 1120
            and abs(setup["nominal_rear_share"] - (.65 if loose else .55)) < 1e-5
            and setup["setup"]["driver_aids"] == {"traction_control": "Auto", "abs": "High"}
            and setup["setup"]["tire_type"] == "Racing"
            and (case != "gravel" or setup["road_wear"] == (not control)), "Wrong preset")
    require(len(physics) > HZ and int(physics[0]["step"]) in (1, 2), "Missing solver start")
    for a, b in zip(physics, physics[1:]):
        require(int(b["step"]) == int(a["step"]) + 1
                and abs(value(b, "time_s")-value(a, "time_s")-1/HZ) < 1e-6, "Solver gap")
    # Initial setup event has dt=0 and no solver link. The historical circle
    # emits one extra frame after restoring its clock, outside the measured lap.
    require(driver and float(driver[0]["dt_s"]) == 0 and not driver[0]["physics_step"], "Missing setup frame")
    frames = driver[1:]
    if frames and case == "circle" and abs(float(frames[-1]["dt_s"]) - 1/30) < 1e-6:
        frames = frames[:-1]
    require(len(frames) >= len(physics)-12 and int(frames[0]["physics_step"]) <= 5
            and int(frames[-1]["physics_step"]) <= int(physics[-1]["step"]), "Short driver trace")
    for i, r in enumerate(frames, int(frames[0]["physics_step"])):
        require(int(r["physics_step"]) == i and abs(value(r, "dt_s")-1/HZ) < 1e-6
                and r["profile"] == "midnight26" and r["ffb_source"] == "virtual"
                and not r["ffb_motor_request"] and not int(r["recoveries"]), "Driver gap, recovery or wrong mode")
    marks = [(int(r["marker"]), int(r["step"])) for r in physics if int(r["marker"])]
    require(marks == [(int(r["marker"]), int(r["physics_step"])) for r in frames if int(r["marker"])],
            "Mismatched event markers")
    return frames


def entry_signature(case, rows):
    # Compare every solver field before the intervention, including the
    # entire first pass for wear. The split starts ahead of the brake marker.
    if case == "gravel":
        end = next((i for i, r in enumerate(rows) if r.get("setup_revision") != rows[0].get("setup_revision")), None)
        require(end is not None, "Missing second gravel setup revision")
    else:
        marker = "2" if case in ("lift", "exit") else "1"
        end = marker_index(rows, marker)
        if case == "split":
            end -= 50
    require(end > HZ, "Short approach")
    digest = hashlib.sha256()
    for r in rows[:end]:
        digest.update((",".join(r.values())+"\n").encode())
    return digest.digest()


def analyze(root, job):
    case, side, repeat, control, speed = job
    sign = 1 if side == "right" else -1
    run = report(root, job)
    case_id = label(*job)
    raw, = (root / case_id / "Saved/Telemetry").glob("*.csv.physics.csv")
    log = raw.with_suffix("").with_suffix("")
    with log.with_suffix(".csv.setups.jsonl").open(encoding="utf-8-sig") as f:
        setups = {e["setup_revision"]: e for e in map(json.loads, f)}
    driver, physics = list(read_csv(log)), list(checked_steps(raw))
    revisions = [run["setup_revision"]] if case == "circle" else run["revisions"]
    require(len(revisions) == (3 if case == "gravel" else 1)
            and revisions == list(dict.fromkeys(int(r["setup_revision"]) for r in physics))
            and revisions == list(dict.fromkeys(int(r["setup_revision"]) for r in driver)), "Unexpected reset")
    results = []
    for lap, rev in enumerate(revisions, 1):
        rows = [r for r in physics if int(r["setup_revision"]) == rev]
        frames = [r for r in driver if int(r["setup_revision"]) == rev]
        active = check_trace(frames, rows, setups[rev], case, control)
        if case == "circle":
            result = dict(zip(COLUMNS, circle(run, frames, rows)))
        elif case == "slalom":
            result = slalom(rows, sign)
        elif case == "split":
            result = split_brake(rows, sign, control)
        elif case == "crest":
            result = landing(rows)
        elif case == "gravel":
            result = gravel(rows, active, sign, control, lap)
        else:
            result = pedal(rows, active, run, case, sign, control)
        results.append(result)
    if case != "circle":
        target = {"slalom": 55, "crest": 94, "gravel": 45, "split": 80, "trail": 80}.get(case, 60)
        require(all(abs(r["speed_kmh"]-target) < 1 for r in results), "Missed target speed")
    entry = entry_signature(case, physics) if case in PAIRED else None
    return results, [case_id, len(physics), len(driver), hashlib.sha256(raw.read_bytes()).hexdigest()], entry


def write_csv(path, header, data):
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(header)
        writer.writerows(data)


def verify_win64(root, recovery=False):
    """Optional exact replay gate. Never replace the checked-in reference."""
    base = Path(__file__).resolve().parents[1] / "benchmarks"
    reference = {r["case"]: r for r in read_csv(base / "driving-traces-win64.csv")}
    if recovery:
        reference.update({r["case"]: r for r in read_csv(base / "recovery-traces-win64.csv")})
    current = {r["case"]: r for r in read_csv(root / "traces.csv")}
    changed = [k for k in sorted(reference.keys() | current.keys()) if reference.get(k) != current.get(k)]
    require(not changed, f"Different Win64 captures: {', '.join(changed)}")
    def metrics(path):
        return {tuple(r[k] for k in ("case", "direction", "variant", "pass", "metric")): r for r in read_csv(path)}
    expected_metrics = metrics(base / "driving-win64.csv")
    if recovery:
        expected_metrics.update(metrics(base / "recovery-win64.csv"))
    require(metrics(root / "driving.csv") == expected_metrics,
            "Maneuver metrics differ from Win64 reference")
    laps = {(int(r["target_kmh"]), r["turn"]): r for r in read_csv(base / "cornering-win64.csv")
            if r["phase"] == "circle" and r["batch"] in ("study", "edge")}
    for r in read_csv(root / "circles.csv"):
        expected = laps[int(r["target_kmh"]), r["turn"]]
        require(all(r[k] == expected[k] for k in ("samples_md5", "accepted", "status")),
                f"Different skidpad result in {r['run_id']}")
    print("Matched the Win64 suspension reference." if recovery else "Matched the original Win64 driving reference.")


def summarize(root):
    groups, circles, traces, entries, hashes = {}, [], [], {}, {}
    for job in matrix():
        case, side, repeat, control, speed = job
        try:
            results, trace, entry = analyze(root, job)
            if entry:
                key = case, side, repeat
                require(entries.setdefault(key, entry) == entry, "Test and control approaches differ")
        except Exception as exc:
            raise ValueError(f"{label(*job)}: {exc}") from exc
        traces.append(trace)
        hashes.setdefault((case, side, control, speed), set()).add(trace[-1])
        if case == "circle":
            circles.append([repeat] + [results[0][k] for k in COLUMNS])
            continue
        direction = ("forward" if side == "right" else "reverse") if case in ("gravel", "crest") else side
        for lap, result in enumerate(results, 1):
            for metric, v in result.items():
                key = case, direction, "control" if control else "test", lap, metric
                groups.setdefault(key, []).append(v)
    data = []
    for key, values in groups.items():
        require(len(values) == REPEATS, f"Missing repeats for {key}")
        stats = [median(values), max(values)-min(values)] if all(isinstance(v, (float, int))
                                                                for v in values) else ["", ""]
        data.append([*key, *(round(v, 5) if isinstance(v, float) else v for v in values + stats)])
    write_csv(root / "driving.csv", "case direction variant pass metric run1 run2 run3 median range".split(), data)
    write_csv(root / "circles.csv", ["repeat"] + COLUMNS, circles)
    write_csv(root / "traces.csv", "case solver_steps driver_rows solver_sha256".split(), traces)
    print(f"Checked {len(traces)} runs, {sum(t[1] for t in traces):,} solver steps at {HZ} Hz.")
    identical = sum(len(v) == 1 for v in hashes.values())
    render(root, identical, len(hashes))
    print(f"Identical solver traces in {identical}/{len(hashes)} conditions.")
    print(f"Accepted {sum(c[5] for c in circles)} of {len(circles)} laps. Open {root / 'report.html'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--package", type=Path, help="Packaged directory containing CarSim.exe")
    source.add_argument("--analyze", type=Path, help="Recheck an existing capture without running Unreal")
    parser.add_argument("--output", type=Path, help="New capture directory under builds/tests by default")
    parser.add_argument("--workers", type=int, choices=(1, 2, 3), default=1)
    check = parser.add_mutually_exclusive_group()
    check.add_argument("--verify-win64", action="store_true", help="Require the original Win64 driving reference")
    check.add_argument("--verify-recovery", action="store_true", help="Require the updated Win64 suspension reference")
    args = parser.parse_args()
    if args.analyze:
        if args.output:
            parser.error("--output requires --package")
        dest = args.analyze
    else:
        dest = args.output or Path(__file__).resolve().parents[1] / "builds/tests" / datetime.now().strftime("drive-%Y%m%d-%H%M%S")
        capture(args.package, dest.resolve(), args.workers)
    summarize(dest.resolve())
    if args.verify_win64 or args.verify_recovery:
        verify_win64(dest.resolve(), args.verify_recovery)
