"""Bake one RallyKit layout into a standalone, data-only stage pack (Python 3.10+)."""
import argparse
import ast
import json
import math
import re
import struct
import tempfile
import zipfile
import zlib
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def array(archive, name, dtype, tail):
    # The supplied NPZ uses uncompressed C-order arrays inside a ZIP container.
    filename = name + ".npy"
    matches = [item for item in archive.infolist() if item.filename == filename]
    require(len(matches) == 1, f"Expected one {filename}")
    entry = matches[0]
    require(10 <= entry.file_size < 64 * 1024**2, f"Invalid {name} file size")
    raw = archive.read(entry)
    require(raw[:8] == b"\x93NUMPY\x01\x00", f"Expected NPY 1.0 for {name}")
    start = 10 + int.from_bytes(raw[8:10], "little")
    require(10 < start <= len(raw) and raw[start-1] == 10, f"Invalid {name} header length")
    try:
        info = ast.literal_eval(raw[10:start].decode("ascii"))
    except (ValueError, SyntaxError, RecursionError) as error:
        raise ValueError(f"Malformed {name} header") from error
    shape = info.get("shape") if isinstance(info, dict) else None
    require(isinstance(shape, tuple) and len(shape) == len(tail)+1 and shape[1:] == tail
            and all(type(n) is int and 0 <= n <= 2_000_000 for n in shape)
            and info.get("descr") == dtype and info.get("fortran_order") is False,
            f"Unsupported {name} layout")
    data = raw[start:]
    require(len(data) == math.prod(shape)*int(dtype[-1]), f"Invalid {name} byte count")
    if dtype in ("<f4", "<f8"):
        values = struct.iter_unpack("<f" if dtype == "<f4" else "<d", data)
        require(all(math.isfinite(v) for v, in values), f"Nonfinite {name} value")
    return data


def make_pack(layout):
    exports = layout / "exports"
    doc = read(exports / "road-and-buildings.json")
    stage, line = doc["stage"], doc["auto_road"]
    require(doc["axes"] == "east, north, up" and not stage["closed"] and stage["surface"] == "gravel",
            "Expected open local ENU gravel road")
    require(re.fullmatch("[a-z][a-z0-9-]{0,62}", stage["id"]), "Bad stage ID")
    length = stage["measured_horizontal_m"]
    with zipfile.ZipFile(exports / "stage-meshes.npz") as archive:
        land = array(archive, "terrain_enu", "<f4", (3,))
        faces = array(archive, "triangles", "<i4", (3,))
        trees = array(archive, "trees_xyzh", "<f4", (4,))
        bed = array(archive, "gravel_enu", "<f4", (17, 3))
        stations = [x for x, in struct.iter_unpack("<d", array(archive, "stations", "<f8", ()))]
    rows = len(stations)
    require(rows >= 2, "Missing road stations")
    widths = stage.get("half_width_m")
    centers = line.get("xyz")
    require(isinstance(centers, list) and all(isinstance(p, list) and len(p) == 3 and
            all(type(v) in (int, float) and math.isfinite(v) for v in p) for p in centers),
            "Invalid centerline coordinates")
    require(isinstance(widths, list) and len(widths) == len(centers) and
            all(type(w) in (int, float) and math.isfinite(w) and w > 0 for w in widths),
            "Expected one positive finite half-width per centerline point")
    start = min(range(rows), key=lambda i: abs(stations[i]))
    finish = start + len(line["xyz"]) - 1
    require(1 < start < finish < rows-1 and len(bed) == rows*204 and
            100 < length <= 50000 and stations[0] <= -10 and stations[-1] >= length+20,
            "Road needs timed geometry, grid and runout")
    require(all(.5 < b-a < 1.5 for a,b in zip(stations, stations[1:])), "Invalid station spacing")
    for i, center in enumerate(line["xyz"]):
        row = start+i
        require(abs(stations[row] - i*length/(finish-start)) < .05 and
                math.dist(center, struct.unpack_from("<3f", bed, row*204+96)) < .005,
                f"Centerline mismatch at sample {i}")
        width = math.dist(center[:2], struct.unpack_from("<2f", bed, row*204))
        require(abs(width-stage["half_width_m"][i]) < .005, "Road edge mismatch")
    counts = (len(land)//12, len(faces)//12, len(trees)//16, rows, start, finish)
    require(3 <= counts[0] <= 1000000 and 1 <= counts[1] <= 2000000 and counts[2] <= 200000,
            "Stage exceeds the single-level terrain or forest budget")
    require(all(0 <= i < counts[0] for i, in struct.iter_unpack("<i", faces)), "Invalid terrain index")

    # Keep transforms at their original world positions, including the controls outside timing.
    kit = layout.parent / "RallyKit" / "assets"
    ids = {}
    for collection in ("catalog", "weekend", "service", "vsc"):
        source = kit / (collection + ".json")
        if collection != "catalog" and not source.exists():
            continue
        for asset in read(source)["assets"]:
            key = "rallykit." + Path(asset["file"]).stem
            require(ids.setdefault(asset["name"], key) == key, "Ambiguous RallyKit asset name")

    props = []
    for item in read(exports/"rally-props.json")["items"]:
        east, north, up = item["xyz"]
        yaw = (90 - math.degrees(item["yaw"]) + 180) % 360 - 180
        require(item["asset"] in ids, "Unknown RallyKit asset")
        props.append([ids[item["asset"]], east, -north, up, yaw])
    draft = read(exports/"pace-note-drafts.json")
    require(abs(draft["length_m"]-length)<.01, "Notes do not match road")
    calls = [[note["m"], note["text"]] for note in draft["forward"] if note["kind"] != "control"]
    require(len(props)<=128 and len(calls)<=512 and all(0<=m<=length and 0<len(t)<=48 for m,t in calls),
            "Unsupported dressing or notes")
    info = dict(id=stage["id"], name=layout.name.replace("-", " "), length_m=length,
                splits_m=[length/3, length*2/3], calls=calls, props=props,
                source=doc["source"], attribution=doc["attribution"], origin=doc["origin"], crs=doc["crs"])
    meta = json.dumps(info, allow_nan=False, ensure_ascii=False, separators=(",", ":")).encode()
    payload = struct.pack("<7I", len(meta), *counts) + meta + land + faces + trees + bed
    require(len(meta)<=131072 and len(payload)<64*1024**2-8, "Oversized stage")
    return info, struct.pack("<4sI", b"MRS1", zlib.crc32(payload))+payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("layout", type=Path, help="External layout folder, e.g. ../rally-maps/Shag-Pond")
    parser.add_argument("--output", type=Path, default=Path.home()/"MaineRacing"/"Stages")
    parser.add_argument("--check", action="store_true", help="Verify the installed pack against the source")
    args = parser.parse_args()
    info, data = make_pack(args.layout.resolve())
    target = args.output / (info["id"]+".mrstage")
    if args.check:
        require(target.read_bytes() == data, "Installed stage differs from source")
    else:
        args.output.mkdir(exist_ok=True, parents=True)
        temp = None
        try:
            with tempfile.NamedTemporaryFile(dir=args.output, delete=False) as tmp:
                temp = Path(tmp.name)
                tmp.write(data)
            temp.replace(target)
        finally:
            if temp is not None:
                temp.unlink(missing_ok=True)
    print(f"{target} | {info['length_m']:.3f} m | {len(info['props'])} props | {len(info['calls'])} calls | {len(data)} bytes")


if __name__ == "__main__":
    main()
