"""Paired jump sensitivity tests. Use the exact executable for both sides of the A/B."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path

from driving_suite import landing, read_csv, require, simulate, write_csv


def matrix():
    for side in ("right", "left"):
        for hz, offset, kmh in [(120, 0, 94), (240, 0, 94), (480, 0, 94),
                                (120, -25, 94), (120, 25, 94), (120, 0, 88), (120, 0, 100)]:
            for variant in ("prior", "recovery"):
                yield side, hz, offset, kmh, variant


def case_name(job):
    return "-".join(map(str, job))


def launch(exe, root, job):
    side, hz, offset, kmh, variant = job
    options = ["-CarTest=suite_crest", f"-SuiteSide={side}", f"-SuiteCrestHz={hz}",
               f"-SuiteOffsetCm={offset}", f"-SuiteApproachKmh={kmh}"]
    if variant == "prior":
        options.append("-CarNoJounce")
    name = case_name(job)
    require(simulate(exe, root, name, options, hz) == 0, f"Process error in {name}")
    print(name, flush=True)


def measure(root, job):
    side, hz, offset, kmh, variant = job
    name = case_name(job)
    info = json.loads((root / f"{name}.json").read_text(encoding="utf-8-sig"))
    require(info["passed"] and info["test"] == "suite_crest" and info["side"] == side
            and (info["hz"], info["offset_cm"], info["target_kmh"]) == (hz, offset, kmh),
            f"Wrong setup or incomplete run in {name}")
    raw, = (root / name / "Saved/Telemetry").glob("*.csv.physics.csv")
    with raw.with_suffix("").with_suffix(".setups.jsonl").open(encoding="utf-8-sig") as f:
        setup = list(map(json.loads, f))[-1]
    require(setup["progressive_stop"] == (variant == "recovery") and setup["peak_torque_nm"] == 922
            and setup["compliant_suspension"] and setup["setup"]["dirt_balance"] == "Sport",
            f"Wrong vehicle in {name}")
    rows = list(read_csv(raw))
    # At high rates the first engine frames before the experiment clock
    # activates use the world default. Require a full second before coasting.
    marker, = [i for i, r in enumerate(rows) if int(r["marker"]) == 1]
    require(marker > hz, f"No run-up in {name}")
    for i in range(marker-hz, len(rows)):
        r = rows[i]
        require(not int(r["dropped"]) and int(r["step"]) == int(rows[i-1]["step"])+1
                and abs(float(r["dt_s"])-1/hz) < 1e-6
                and abs(float(r["time_s"])-float(rows[i-1]["time_s"])-1/hz) < 1e-6
                and int(r["setup_revision"]) == setup["setup_revision"], f"Trace gap in {name}")
    metrics = landing(rows, hz)
    require(abs(metrics["speed_kmh"]-kmh) < 1, f"Approach speed in {name}")
    result = dict(direction="forward" if side == "right" else "reverse", hz=hz, offset_cm=offset,
                  target_kmh=kmh, variant=variant, **metrics)
    for key in ("chassis_hits", "peak_impulse_ns", "sum_impulse_ns"):
        result[key] = info[key]
    result["solver_sha256"] = hashlib.sha256(raw.read_bytes()).hexdigest()
    return {k: round(v, 5) if isinstance(v, float) else v for k, v in result.items()}


def summarize(root):
    data = [measure(root, job) for job in matrix()]
    improved = 0
    for prior, new in zip(data[::2], data[1::2]):
        require(abs(prior["speed_kmh"]-new["speed_kmh"]) < .1, "Unmatched jump speeds")
        if (isinstance(new["settle_s"], float) and isinstance(prior["settle_s"], float)
                and new["settle_s"] < prior["settle_s"]
                and new["vertical_50ms_g"] < prior["vertical_50ms_g"]):
            improved += 1
        print(prior["direction"], prior["hz"], prior["offset_cm"], prior["target_kmh"],
              "50 ms g", prior["vertical_50ms_g"], new["vertical_50ms_g"],
              "heading", prior["end_yaw_deg"], new["end_yaw_deg"],
              "settle", prior["settle_s"], new["settle_s"])
    write_csv(root / "landing.csv", list(data[0]), [list(r.values()) for r in data])
    print(f"Lower 50 ms peak and earlier settling in {improved}/{len(data)//2} pairs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="New capture folder, or existing folder to recheck")
    parser.add_argument("--package", type=Path, help="Run the study before analyzing")
    parser.add_argument("--workers", type=int, choices=(1, 2, 3), default=1)
    args = parser.parse_args()
    root = args.directory.resolve()
    if args.package:
        exe = (args.package / "CarSim/Binaries/Win64/CarSim-Win64-Shipping.exe").resolve(strict=True)
        root.mkdir(parents=True)
        (root / "executable.sha256").write_text(hashlib.sha256(exe.read_bytes()).hexdigest() + "\n")
        with ThreadPoolExecutor(max_workers=args.workers) as pool:
            list(pool.map(lambda job: launch(exe, root, job), matrix()))
    summarize(root)
