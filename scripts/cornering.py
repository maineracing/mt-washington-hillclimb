"""Summarize the isolated Test-Cornering runs. Python standard library only."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
from statistics import fmean, median


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        for row in csv.DictReader(f):
            if None in row or None in row.values():
                raise ValueError(f"Malformed row in {path}")
            yield row


def require(ok, message):
    if not ok:
        raise ValueError(message)


def forces(rows, axle):
    # Sum magnitudes per wheel before dividing. Opposite signs must not cancel,
    # and a nearly unloaded inside tire must not dominate the result.
    x = y = force = capacity = clips = loaded = 0
    for row in rows:
        for side in "LR":
            w = axle + side + "_"
            if row[w + "contact"] != "1":
                continue
            limit = float(row[w + "limit_N"])
            if limit <= 1:
                continue
            fx, fy = abs(float(row[w + "fx_N"])), abs(float(row[w + "fy_N"]))
            x += fx
            y += fy
            force += math.hypot(fx, fy)
            capacity += limit
            clips += int(row[w + "clipped"])
            loaded += 1
    require(capacity > 0, "No loaded wheels")
    return [round(v, 4) for v in (x / capacity, y / capacity, force / capacity, clips / loaded)]


def circle(run, driver, physics):
    c, m = run["conditions"], run["metrics"]
    require(run["protocol"] == "race_circle_v1" and c["active_car"] == "670 HP"
            and c["peak_torque_nm"] == 922 and abs(c["nominal_rear_share"] - .55) < 1e-5
            and c["course"]["radius_m"] == 25 and m["static_support_valid"]
            and run["execution_timing"]["physics_mode_restored"], "Invalid race setup or clock")
    sign = c["turn_sign"]
    base = [run["run_id"], c["course"]["target_speed_kmh"], "right" if sign == 1 else "left",
            c["post_lap_pedal"] or "circle", int(run["passed"]), run["status"],
            round(m["driver_radius_correction_saturated_s"], 4), run["samples_digest_md5"]]
    samples_path = Path(run["samples_csv"])
    require(hashlib.md5(samples_path.read_bytes()).hexdigest() == run["samples_digest_md5"].lower(),
            "Lap samples changed")
    # Keep dispersion and steering saturation visible even on rejected laps.
    samples = list(read_csv(samples_path))
    require(len(samples) == m["sample_count"], "Incomplete lap")
    if m["measured_lap_completed"]:
        base.extend([round(m["lateral_acceleration_std_m_s2"], 4), round(m["yaw_rate_std_deg_s"], 4),
                     round(fmean(abs(float(r["steering_input"])) >= .99 for r in samples), 4)])
    else:
        base.extend(["", "", ""])
    if not run["passed"]:
        require(not c["post_lap_pedal"] and (run["status"].startswith("Skidpad departure")
                or (m["sampling_valid"] and not (m["tracking_valid"] and m["speed_valid"]
                                                and m["steady_state_valid"]))),
                "Invalid run cannot establish a cornering bound")
        rejected = base + [""] * (len(COLUMNS) - len(base))
        if m["measured_lap_completed"]:
            rejected[COLUMNS.index("max_radial_error_m")] = round(m["radial_error_max_m"], 4)
        else:
            require(any(abs(math.hypot(float(r["x_m"]) - c["course"]["center_x_m"],
                                       float(r["y_m"]) - c["course"]["center_y_m"]) - 25) >= 1.99
                        for r in driver if r["setup_revision"] == str(run["setup_revision"])),
                    "Departure needs inspection")
        return rejected
    require(m["measured_lap_completed"] and m["sampling_valid"] and m["steady_state_valid"]
            and m["speed_valid"] and m["tracking_valid"], "Lap gates failed")
    if c["post_lap_pedal"]:
        start = m["pulse_start_simulation_s"]
        # Skip pedal take-up and leave room for the final observation to flush.
        lo, hi = start + .10, start + .50
    else:
        lo = float(samples[0]["simulation_time_s"])
        hi = float(samples[-1]["simulation_time_s"])
    frames = [r for r in driver if lo - .0001 <= float(r["time_s"]) <= hi + .0001]
    require(abs(len(frames) - 1 - (hi - lo) * 120) < 3, "Missing game frames")
    if c["post_lap_pedal"]:
        require(max(float(r["steer"]) for r in frames) == min(float(r["steer"]) for r in frames),
                "Steering moved during pulse")
        throttle, brake = ([float(r[k]) for r in frames] for k in ("throttle", "brake"))
        require({"coast": max(throttle + brake) == 0,
                 "trail": max(throttle) == 0 and brake[0] > .48 and 0 < brake[-1] < .12,
                 "power": min(throttle) > .84 and max(brake) == 0}[c["post_lap_pedal"]],
                "Pedal mismatch")
    require(all(r["profile"] == "midnight26" and r["ffb_source"] == "virtual"
                and not r["ffb_motor_request"] and abs(float(r["ffb_command"])) <= .50001
                for r in frames), "Wrong car, wheel or torque bound")
    first, last = int(frames[0]["physics_step"]), int(frames[-1]["physics_step"])
    rev = str(run["setup_revision"])
    window = [r for r in physics if r["setup_revision"] == rev and first <= int(r["step"]) <= last]
    require(len(window) == last - first + 1 and abs(len(window) - len(frames)) <= 2, "Solver gaps")
    mean = lambda rows, field: fmean(float(r[field]) for r in rows)
    values = [m["speed_mean_kmh"], m["lateral_acceleration_inward_mean_m_s2"],
              m["yaw_rate_inward_mean_deg_s"], m["front_roadwheel_angle_inward_mean_deg"],
              m["radial_error_max_m"], min(m["corner_load_mean_n"]), mean(window, "speed_m_s")*3.6,
              sign*mean(window,"lat_g"), mean(window,"long_g"), sign*mean(window,"yaw_rate_deg_s"),
              mean(frames,"ffb_grip"), max(abs(float(r["ffb_counter"])) for r in frames)]
    return base + [round(x, 4) for x in values] + forces(window, "F") + forces(window, "R")


COLUMNS = ("run_id target_kmh turn phase accepted status radius_bound_s samples_md5 "
           "ay_std_m_s2 yaw_std_deg_s near_lock_fraction lap_kmh lap_ay_m_s2 lap_yaw_deg_s "
           "lap_steer_deg max_radial_error_m min_mean_load_N window_forward_kmh window_inward_g "
           "window_long_g window_yaw_deg_s grip_gain max_counter F_x F_y F_use F_clip R_x R_y "
           "R_use R_clip").split()

def summit(run, driver, physics, case):
    require(run["passed"] and not run["recoveries"], "Summit driver failed")
    # The driver frame marks the neighbourhood. Compare contact and tire force
    # within each solver row, never across the two clocks.
    anchor = min(driver, key=lambda r: abs(float(r["station_m"]) - 4075))
    step = int(anchor["physics_step"])
    require(abs(float(anchor["station_m"])-4075) < 1, "Did not reach station")
    window = [r for r in physics if r["setup_revision"] == anchor["setup_revision"]
              and abs(int(r["step"]) - step) <= 24]
    require(len(window) == 49 and all(r["FL_pre_bar_N"] for r in window), "Incomplete summit window")
    zeros = [r for r in window if float(r["FL_tire_load_N"]) == 0]
    require(all(float(r["FL_limit_N"]) == 0 and float(r["FL_fx_N"]) == 0
                and float(r["FL_fy_N"]) == 0 for r in zeros), "Force without support")
    longest = duration = 0
    for r in window:
        duration = duration + 1 if float(r["FL_tire_load_N"]) == 0 else 0
        longest = max(longest, duration)
    return [case, anchor["station_m"], step, round(float(anchor["speed_m_s"])*3.6, 3),
            min(float(r["FL_tire_load_N"]) for r in window), len(zeros), longest,
            sum(int(r["FL_trace_hit"]) for r in zeros),
            sum(int(r["FL_contact"]) for r in zeros),
            sum(float(r["FL_pre_bar_N"] or "inf") < .01 for r in zeros),
            max((float(r["FL_pre_bar_N"] or 0) for r in zeros), default=0)]


def checked_steps(raw):
    for r in read_csv(raw):
        require(int(r["dropped"]) == 0 and abs(float(r["dt_s"]) - 1/120) < 1e-6,
                f"Clock or dropped samples in {raw}")
        yield r


def summarize(root):
    circles, hills = [], []
    entries = {}
    for report in sorted(root.glob("*.json")):
        run = json.loads(report.read_text(encoding="utf-8-sig"))
        if run["test"] not in ("skidpad_race", "hill_ride"):
            continue
        raw, = (root / report.stem / "Saved" / "Telemetry").glob("*.csv.physics.csv")
        driver = list(read_csv(raw.with_suffix("").with_suffix("")))
        physics = checked_steps(raw)
        if run["test"] == "hill_ride":
            with raw.with_suffix("").with_suffix(".setups.jsonl").open(encoding="utf-8-sig") as f:
                setup = list(map(json.loads, f))[-1]
            expected_bar = 0 if report.stem.startswith("nobar-") else 1100
            require(setup["front_bar_n_m"] == expected_bar and setup["peak_torque_nm"] == 922,
                    "Unexpected summit setup")
            hills.append(summit(run, driver, physics, report.stem))
        else:
            result = circle(run, driver, list(physics))
            if result[3] != "circle":
                key = tuple(result[1:3])
                require(entries.setdefault(key, run["samples_digest_md5"]) == run["samples_digest_md5"],
                        "Pedal tests have different entry laps")
            circles.append(result)
    require(circles or hills, "No reports found")
    for dest, labels, data in [
        ("cornering.csv", COLUMNS, circles),
        ("summit.csv", "case station_m step kmh min_N zero_steps longest_steps ray_hits "
         "solver_contacts prebar_zero_steps max_prebar_when_zero_N".split(), hills)
    ]:
        if data:
            with (root / dest).open("w", newline="", encoding="utf-8") as out:
                csv.writer(out, lineterminator="\n").writerows([labels, *data])
            print(f"{len(data)} runs in {root / dest}")


def wheel_pass(path, revision):
    """Audit a driver CSV without opening the wheel. Compare the same hill section."""
    samples = [r for r in read_csv(path) if r.get("ffb_source") == "g920"
               and r["setup_revision"] == str(revision)]
    require(samples and all(r["venue"] == "hill" for r in samples),
            "Expected G920 hill commands. Check the revision and Pro logging.")
    for r in samples:
        command, motor = float(r["ffb_command"]), float(r["ffb_motor_request"])
        require(r["ffb_api_ok"] == "1" and abs(command) <= float(r["ffb_limit_pct"])/100 + .00001
                and abs(abs(command) - abs(motor)) <= .00001,
                f"Check the G920 request at {r['time_s']} s")
    print(f"{len(samples)} successful, bounded G920 requests, including stop commands")
    require(float(samples[0]["station_m"]) <= 10 and float(samples[-1]["station_m"]) >= 850,
            "Comparison requires the first 850 m")
    window = [r for r in samples if 10 <= float(r["station_m"]) < 850]
    require(window and len({r["recoveries"] for r in window}) == 1, "Missing section or a recovery")
    strengths = {int(r["ffb_limit_pct"]) for r in window}
    require(len(strengths) == 1 and 0 not in strengths, "Strength changed or wheel disarmed")
    strength = strengths.pop()
    total = [100 * float(r["ffb_command"]) for r in window]
    road = [strength * float(r["ffb_road"]) for r in window]
    print(f"From 10 to 850 m at {strength}% strength, in percent of full output")
    print("Component        Median     P95    Peak")

    def show(label, values):
        values = sorted(map(abs, values))
        print(f"{label:16} {median(values):6.2f}  {values[int(len(values)*.95)]:6.2f}  {values[-1]:6.2f}")

    show("Combined", total)
    show("Road", road)
    if max(map(abs, total)) < strength - .001:
        show("Steering", [v - y for v, y in zip(total, road)])
    else:
        print("Output capped. Steering cannot be recovered by subtraction.")
    near = min(window, key=lambda r: abs(float(r["station_m"]) - 768))
    print(f"At {near['station_m']} m, front use {near['ffb_front_use']}, "
          f"weight multiplier {near['ffb_grip']}, command {near['ffb_command']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Test-Cornering directory or a G920 driver CSV")
    parser.add_argument("--wheel-revision", type=int, help="Audit a specific physical hill pass")
    args = parser.parse_args()
    if args.wheel_revision is None:
        summarize(args.path)
    else:
        wheel_pass(args.path, args.wheel_revision)
