"""Prepare the 57 matched cases. No simulator launch or overwrite."""
from pathlib import Path
import json
from drive import base


def matrix():
    cases = json.loads(Path(__file__).with_name("cases.json").read_text(encoding="utf-8-sig"))
    springs = {"Front": .90, "Rear": 1.05}
    dampers = dict(springs, FD=.85, RD=.80)
    groups = {}
    for group, name, inputs in cases:
        before = {"pedal": "pedals"}.get(group, group)
        after = "progress" if group in ("guard", "holdout") else "advanced"
        suffix = "ref" if group == "reaction" else "old"
        prefix = before if after == "advanced" else ""
        groups.setdefault(before, {})[f"{name}-{suffix}"] = dict(inputs, ride=springs)
        groups.setdefault(after, {})[f"{prefix}{name}-new"] = dict(inputs, ride=dampers)
    assert sum(map(len, groups.values())) == 114
    return groups


if __name__ == "__main__":
    groups = matrix()
    base.mkdir(exist_ok=True, parents=True)
    if any((base / name).exists() or (base / (name + ".json")).exists() for name in groups):
        raise SystemExit("Existing test series. Use a fresh private data directory.")
    for name, cases in groups.items():
        with (base / (name + ".json")).open("x", encoding="utf-8") as out:
            json.dump(cases, out, indent=2)
        print(name, len(cases))
