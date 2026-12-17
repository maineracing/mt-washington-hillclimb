"""Source-only checks using a synthetic straight road, without the external maps."""
import json
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile
import zlib

from build import make_pack


def npy(dtype, shape, values):
    header = repr(dict(descr=dtype, fortran_order=False, shape=shape))
    header += " "*(-(11+len(header)) % 64) + "\n"
    scalar = {"<f4": "f", "<f8": "d", "<i4": "i"}[dtype]
    return b"\x93NUMPY\x01\x00" + struct.pack("<H", len(header)) + header.encode() + struct.pack(
        f"<{len(values)}{scalar}", *values)


class StageTest(unittest.TestCase):
    def setUp(self):
        root = TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.layout = Path(root.name)/"Pine-Road"
        self.exports = self.layout/"exports"
        self.exports.mkdir(parents=True)
        kit = self.layout.parent/"RallyKit"/"assets"
        kit.mkdir(parents=True)
        (kit/"catalog.json").write_text(json.dumps({"assets": [{"name": "Board", "file": "GLB/board.glb"}]}))
        self.doc = dict(axes="east, north, up", source="fixture", attribution="fixture", origin=[0, 0],
                        crs="fixture", auto_road={"xyz": [[i, 0, 10] for i in range(121)]},
                        stage=dict(id="pine-road", closed=False, surface="gravel", measured_horizontal_m=120,
                                   half_width_m=[3.]*121))
        self.road = self.exports/"road-and-buildings.json"
        self.road.write_text(json.dumps(self.doc))
        objects = [dict(asset="Board", station_m=m, xyz=[m, 4, 10], yaw=0) for m in (-4, 125)]
        (self.exports/"rally-props.json").write_text(json.dumps(dict(items=objects)))
        calls = [dict(m=0, text="Start", kind="control"), dict(m=50, text="Crest", kind="crest")]
        (self.exports/"pace-note-drafts.json").write_text(json.dumps(dict(length_m=120, forward=calls)))
        stations = list(range(-10, 141))
        bed = [c for x in stations for y in range(-8,9) for c in (x, y*3/8, 10)]
        with ZipFile(self.exports/"stage-meshes.npz", "w") as archive:
            archive.writestr("terrain_enu.npy", npy("<f4", (3,3), [-100,-30,9, 250,-30,9, 60,100,9]))
            archive.writestr("triangles.npy", npy("<i4", (1,3), [0,1,2]))
            archive.writestr("trees_xyzh.npy", npy("<f4", (0,4), []))
            archive.writestr("gravel_enu.npy", npy("<f4", (151,17,3), bed))
            archive.writestr("stations.npy", npy("<f8", (151,), stations))

    def test_pack(self):
        meta, blob = make_pack(self.layout)
        magic, crc, size, *counts = struct.unpack_from("<4s8I", blob)
        self.assertEqual(magic, b"MRS1")
        self.assertEqual(crc, zlib.crc32(blob[8:]))
        self.assertEqual(counts, [3, 1, 0, 151, 10, 130])
        self.assertEqual(meta, json.loads(blob[36:36+size]))
        self.assertEqual(meta["calls"], [[50,"Crest"]])
        self.assertEqual(meta["splits_m"], [40,80])
        self.assertEqual(meta["props"], [["rallykit.board",x,-4,10,90] for x in (-4,125)])
        self.assertEqual(make_pack(self.layout)[1], blob)

    def test_optional_collections(self):
        kit = self.layout.parent/"RallyKit"/"assets"
        for collection in ("weekend", "service", "vsc"):
            (kit/(collection+".json")).write_text(json.dumps(
                {"assets": [{"name": collection, "file": f"GLB/{collection}.glb"}]}))
            (self.exports/"rally-props.json").write_text(json.dumps(
                {"items": [dict(asset=collection, xyz=[0, 4, 10], yaw=0)]}))
            self.assertEqual(make_pack(self.layout)[0]["props"][0][0], "rallykit."+collection)

    def test_bad_road(self):
        for key, value in (("id", "../bad"), ("closed", True), ("half_width_m", [2.]*121)):
            old = self.doc["stage"][key]
            self.doc["stage"][key] = value
            self.road.write_text(json.dumps(self.doc))
            with self.assertRaises(ValueError):
                make_pack(self.layout)
            self.doc["stage"][key] = old


if __name__ == "__main__":
    unittest.main()
