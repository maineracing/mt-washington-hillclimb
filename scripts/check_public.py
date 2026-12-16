"""Check for accidental inclusion of personal data and generated reports."""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "unreal/CarSim/Content/Data"
PRIVATE = re.compile(
    r"(^|/)(vehicle-lab-sync/|pairing\.json$|vehicle-lab-sync-v1$|vehicle-lab-notes.*\.json$|"
    r"\d{8}_\d{6}_\d+\.csv(?:\.|$))|\.(?:sqlite\d*|db)(?:$|-)|\.csv\.(?:setups\.jsonl|physics\.csv)$", re.I)
MARKERS = (b"SQLite format 3", b"vehicle-lab-notes-v1", b'data-notebook="sqlite"',
           b"CREATE TABLE IF NOT EXISTS race_notes", b"Capture latest setup")
SOURCES = {"vehicle-lab/web/telemetry.html", "vehicle-lab/scripts/notebook.py",
           "vehicle-lab/scripts/test_notebook.py", "vehicle-lab/scripts/test_telemetry.mjs"}


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def check(staged):
    args = ("diff", "--cached", "--name-only", "--diff-filter=ACMRT", "-z") if staged else (
        "ls-files", "--cached", "--others", "--exclude-standard", "-z")
    files = set(git(*args).decode().split("\0")) - {""}
    if not staged:
        # Unreal also ships ignored files in this folder.
        files.update(p.relative_to(ROOT).as_posix() for p in DATA.rglob("*") if p.is_file() or p.is_symlink())
    failures = []
    for name in sorted(files):
        path = ROOT / name
        if (name.startswith("vehicle-lab/") and name not in SOURCES
                and path.suffix.lower() in {".html", ".csv", ".json", ".jsonl", ".log", ".mov", ".mp4", ".webm"}):
            failures.append(name)
            continue
        if PRIVATE.search(name) or (not staged and DATA in path.parents and path.is_symlink()):
            failures.append(name)
            continue
        if path.suffix.lower() not in {".html", ".htm", ".js", ".mjs", ".py", ".ts", ".json"}:
            continue
        if path == Path(__file__).resolve():
            continue
        if not staged and not path.is_file():
            continue
        contents = git("show", ":" + name) if staged else path.read_bytes()
        if name == "vehicle-lab/web/telemetry.html" and not all(
                key in contents for key in (b"__CAR_CSV__", b"__CAR_PHYSICS__", b"__CAR_SETUPS__")):
            failures.append(name)
        elif name not in SOURCES and any(marker in contents for marker in MARKERS):
            failures.append(name)
    if failures:
        raise SystemExit("Review private files before publishing:\n" + "\n".join(failures))
    print(f"PASS public boundary ({len(files)} paths)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged", action="store_true", help="Review only the proposed Git commit")
    check(parser.parse_args().staged)
