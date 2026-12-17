"""Derive the offline Unreal viewer without notebook or companion-only channels."""
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "vehicle-lab/web/telemetry.html"
OUTPUT = ROOT / "unreal/CarSim/Content/Data/telemetry.html"


def offline(source):
    result = []
    end = None
    for line in source.splitlines(keepends=True):
        token = line.strip()
        if token in ("<!-- companion -->", "/* companion */"):
            if end:
                raise ValueError("Nested companion block")
            end = token.replace("companion", "/companion")
        elif token in ("<!-- /companion -->", "/* /companion */"):
            if end != token:
                raise ValueError("Unexpected companion block end")
            end = None
        elif not end:
            result.append(line)
    if end:
        raise ValueError("Unclosed companion block")
    header = "<!-- Generated from vehicle-lab/web/telemetry.html by scripts/build_viewer.py -->"
    return "".join(result).replace("<!doctype html>", "<!doctype html>\n" + header, 1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    page = offline(SOURCE.read_text(encoding="utf-8"))
    if parser.parse_args().check:
        if OUTPUT.read_bytes() != page.encode("utf-8"):
            raise SystemExit("Run python -B scripts/build_viewer.py to update the offline viewer")
    else:
        OUTPUT.write_bytes(page.encode("utf-8"))
