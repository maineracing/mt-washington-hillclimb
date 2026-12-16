"""Check for accidental inclusion of personal data and generated reports."""
import argparse
import os
from pathlib import Path
import re
import stat
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DATA = Path("unreal/CarSim/Content/Data")
PRIVATE = re.compile(
    r"(^|/)(vehicle-lab-pro/|vehicle-lab-sync/|pairing\.json$|vehicle-lab-sync-v1$|vehicle-lab-notes.*\.json$|"
    r"\d{8}_\d{6}_\d+(?:_\d+)?\.csv(?:\.|$))|\.(?:sqlite\d*|db)(?:$|-)|\.csv\.(?:setups\.jsonl|physics\.csv)$", re.I)
# Adjacent literals keep this file scannable too. Match embedded ASCII and UTF-16
# even in unknown extensions and binaries, without decoding entire assets.
SIGNATURES = ('SQLite ' 'format 3', 'vehicle-lab-' 'notes-v1', 'data-notebook=' '"sqlite"', 'Feedback:' '[[', 'Support:' '[wheelGroup',
              'CREATE TABLE IF NOT EXISTS ' 'race_notes', 'Capture latest ' 'setup')
MARKERS = tuple(s.encode(enc) for enc in ("utf-8", "utf-16-le", "utf-16-be") for s in SIGNATURES)
OVERLAP = max(map(len, MARKERS)) - 1


SOURCES = {"vehicle-lab/web/telemetry.html", "vehicle-lab/scripts/notebook.py",
           "vehicle-lab/scripts/test_notebook.py", "vehicle-lab/scripts/test_telemetry.mjs"}


EXPERIMENT_INPUTS = {
    "experiments/morton-balance/cases.json",
    "experiments/morton-balance/compare.html",
    "experiments/morton-ride/review.html",
    "experiments/surface-lab/comparison.html",
    "experiments/corner-lab/review.html",
    "experiments/slide/lab.html",
    "experiments/slide/load.html",
}


def restricted(name):
    if name.casefold().startswith("experiments/") and name not in EXPERIMENT_INPUTS:
        if Path(name).suffix.lower() in {".json", ".jsonl", ".csv", ".html", ".mov", ".mp4",
                                        ".webm", ".png", ".log", ".zip", ".mrstage", ".rkm"}:
            return True
    return PRIVATE.search(name) or (name.casefold().startswith("vehicle-lab/") and name not in SOURCES
        and Path(name).suffix.lower() in {".html", ".csv", ".json", ".jsonl", ".log", ".mov", ".mp4", ".webm"})


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def linked(path):
    info = path.lstat()
    return stat.S_ISLNK(info.st_mode) or bool(getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def contains_marker(stream, remaining=None, name=None):
    required = {b"__CAR_CSV__", b"__CAR_PHYSICS__", b"__CAR_SETUPS__"} if name == "vehicle-lab/web/telemetry.html" else set()
    markers = MARKERS[::len(SIGNATURES)] if name in SOURCES else MARKERS
    if name in {"vehicle-lab/README.md", "vehicle-lab/docs/telemetry.md"}:
        markers = tuple(m for m in markers if m != b"Capture latest " b"setup")
    matched, tail = False, b""
    while remaining is None or remaining:
        block = stream.read(65536 if remaining is None else min(remaining, 65536))
        if not block:
            if remaining:
                raise SystemExit("Truncated Git object.")
            break
        if remaining is not None:
            remaining -= len(block)
        data = tail + block
        required = {key for key in required if key not in data}
        matched = matched or any(marker in data for marker in markers)
        tail = data[-OVERLAP:]
    return matched or bool(required)


def staged_files():
    changed = set(git("diff", "--cached", "--no-renames", "--name-only", "--diff-filter=ACMT", "-z").split(b"\0"))
    changed.discard(b"")
    for entry in git("ls-files", "--stage", "-z").split(b"\0"):
        if not entry:
            continue
        meta, name = entry.split(b"\t", 1)
        mode, oid, stage = meta.split()
        if stage != b"0":
            raise SystemExit("Resolve index conflicts before publishing.")
        if name in changed:
            changed.remove(name)
            yield os.fsdecode(name), mode, oid.decode("ascii")
    if changed:
        raise SystemExit("Could not resolve every changed path in the Git index.")


def packaged_files(folder):
    # Never descend through Windows junctions, including at the Data root.
    for path in folder.iterdir():
        if linked(path) or not path.is_dir():
            yield path.relative_to(ROOT).as_posix()
        else:
            yield from packaged_files(path)


def working_files():
    base = ROOT
    for part in DATA.parts:
        base /= part
        try:
            if linked(base) or not base.is_dir():
                raise SystemExit(f"Invalid packaged directory: {base}")
        except FileNotFoundError:
            break
    files = {os.fsdecode(s) for s in git("ls-files", "--cached", "--others", "--exclude-standard", "-z").split(b"\0") if s}
    if base.is_dir() and base == ROOT / DATA:
        files.update(packaged_files(base))
    return files


def check(staged):
    failures = []
    count = 0
    if staged:
        data = Path(DATA.as_posix().casefold())
        with subprocess.Popen(["git", "cat-file", "--batch"], cwd=ROOT, stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE) as proc:
            for name, mode, oid in staged_files():
                count += 1
                path = Path(name.casefold())
                packaged = path == data or data in path.parents or path in data.parents
                if restricted(name) or (packaged and mode not in (b"100644", b"100755")):
                    failures.append(name)
                elif mode != b"160000":
                    proc.stdin.write((oid + "\n").encode("ascii"))
                    proc.stdin.flush()
                    header = proc.stdout.readline().split()
                    if len(header) != 3 or header[:2] != [oid.encode("ascii"), b"blob"]:
                        raise SystemExit(f"Missing staged blob for {name}")
                    if contains_marker(proc.stdout, int(header[2]), name):
                        failures.append(name)
                    if proc.stdout.read(1) != b"\n":
                        raise SystemExit(f"Truncated staged blob for {name}")
            proc.stdin.close()
            if proc.wait():
                raise SystemExit("Git failed to read the index.")
    else:
        for name in sorted(working_files()):
            count += 1
            path = ROOT / name
            if restricted(name):
                failures.append(name)
                continue
            try:
                if any(linked(ROOT / p) for p in reversed(Path(name).parents) if p != Path(".")) or linked(path):
                    if ROOT / DATA in path.parents:
                        failures.append(name)
                    continue
            except FileNotFoundError:
                continue
            if path.is_file():
                with path.open("rb") as stream:
                    if contains_marker(stream, name=name):
                        failures.append(name)
    if failures:
        raise SystemExit("Review private files before publishing:\n" + "\n".join(sorted(failures)))
    print(f"PASS public boundary ({count} paths)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged", action="store_true", help="Review only the proposed Git commit")
    check(parser.parse_args().staged)
