"""Build an offline review for a previously saved Vehicle Lab drive."""

import argparse
import base64
import html
from pathlib import Path


TEMPLATE = Path(__file__).resolve().parents[1] / "web/telemetry.html"


def viewer_page():
    """Embed the local replay and clip controls in the viewer and standalone reports."""
    page = TEMPLATE.read_text(encoding="utf-8")
    scripts = "\n".join(TEMPLATE.with_name(name).read_text(encoding="utf-8")
                        for name in ("replay.js", "drive_review.js"))
    page = page.replace("connect-src 'none'", "media-src blob:; connect-src 'none'")
    return page.replace("</body>", "<script>\n" + scripts + "\n</script></body>")


def build_report(csv_path, output, revision=None, compare=None, start=None, landing=False, road=False, wheel=False):
    if csv_path.suffix.lower() != ".csv" or output.suffix.lower() != ".html":
        raise ValueError("Expected a driving CSV and an HTML destination")
    if output.resolve() == TEMPLATE.resolve():
        raise ValueError("Choose an output outside the viewer template")
    if csv_path.name.endswith(".csv.physics.csv"):
        csv_path = csv_path.with_name(csv_path.name[:-len(".physics.csv")])
    if not csv_path.is_file():
        raise FileNotFoundError(csv_path)
    page = viewer_page()
    if revision is not None:
        page = page.replace('data-pick=""', f'data-pick="{int(revision)}"')
    if compare is not None:
        page = page.replace('data-compare=""', f'data-compare="{int(compare)}"')
    if start is not None:
        page = page.replace('data-start=""', f'data-start="{float(start)}"')
    if landing:
        page = page.replace('data-landing=""', 'data-landing="yes"')
    if road:
        page = page.replace('data-road=""', 'data-road="yes"')
    if wheel:
        page = page.replace('data-wheel=""', 'data-wheel="yes"')
    page = page.replace("__CAR_TRIM__", "no")
    for key, suffix in [("SETUPS", ".setups.jsonl"), ("PHYSICS", ".physics.csv"), ("CSV", "")]:
        path = csv_path.with_name(csv_path.name + suffix)
        data = base64.b64encode(path.read_bytes()).decode("ascii") if path.exists() else ""
        page = page.replace(f"__CAR_{key}__", data)
    page = page.replace("__CAR_NAME__", html.escape(csv_path.name, quote=True))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(page, encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--revision", type=int, help="Select this setup revision on opening")
    parser.add_argument("--compare", type=int, help="Overlay this revision as run B")
    view = parser.add_mutually_exclusive_group()
    view.add_argument("--start", type=float, help="First visible second in the run")
    view.add_argument("--landing", action="store_true", help="Align the chassis plots at first landing")
    view.add_argument("--road", action="store_true", help="Compare Mini Rally surface wear by distance")
    view.add_argument("--wheel", action="store_true", help="Open the latest driver run with wheel commands")
    args = parser.parse_args()
    target = args.output or args.csv.with_suffix(".html")
    build_report(args.csv, target, args.revision, args.compare, args.start, args.landing, args.road, args.wheel)
    print(target.resolve())
