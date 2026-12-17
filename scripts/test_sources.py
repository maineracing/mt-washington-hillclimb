"""Source-only regression fixtures. Never modify the checkout or use installed data."""
import base64
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import check_content
import check_public
import check_scenery
import telemetry_report


class SourceTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_scenery_transforms(self):
        counts = (('tree', 1), ('boulder', 1))
        path = self.root / 'scenery.csv'

        def read(rows):
            path.write_text(','.join(check_scenery.FIELDS) + '\n' + rows, encoding='utf-8')
            return check_scenery.read_layout(path, counts)

        tree = 'tree,0,1,2,3,0,1,1,4\n'
        rock = 'boulder,0,5,6,7,180,1,2,3\n'
        original = read(tree + rock)
        check_scenery.compare(original, read(tree + rock.replace(',5,', ',5.0009,').replace('180', '-180')))
        for bad in (tree, rock + tree, tree + rock * 2, tree.replace(',1,2,', ',2,1,') + rock,
                    tree + rock.replace(',6,', ',6.002,'), tree + rock.replace('180', '179'),
                    tree + rock.replace(',3\n', ',3.1\n'), tree + rock.replace(',7,', ',nan,')):
            with self.subTest(rows=bad), self.assertRaises(ValueError):
                check_scenery.compare(original, read(bad))

    def test_public_markers_cross_buffer_boundaries(self):
        for marker in check_public.MARKERS:
            data = b"x" * 65535 + marker
            self.assertTrue(check_public.contains_marker(io.BytesIO(data)))
            self.assertFalse(check_public.contains_marker(io.BytesIO(data), 65535))
        with self.assertRaises(SystemExit):
            check_public.contains_marker(io.BytesIO(b"x"), 2)

    def test_personal_outputs_and_templates(self):
        for path in ("pairing.json", "Notebook/notes.sqlite3", "vehicle-lab/replay.mp4",
                     "experiments/session.csv", "experiments/report.html", "experiments/frame.png"):
            self.assertTrue(check_public.restricted(path), path)
        self.assertFalse(check_public.restricted("experiments/slide/lab.html"))
        viewer = "vehicle-lab/web/telemetry.html"
        self.assertTrue(check_public.contains_marker(io.BytesIO(b"embedded recording"), name=viewer))
        raw = (check_public.ROOT / viewer).read_bytes()
        self.assertFalse(check_public.contains_marker(io.BytesIO(raw), name=viewer))
        self.assertTrue(check_public.contains_marker(io.BytesIO(raw.replace(b"__CAR_CSV__", b"blob")), name=viewer))

    def test_staged_packaged_symlink(self):
        def git(*args, data=None):
            return subprocess.check_output(["git", *args], cwd=self.root, input=data).strip()

        git("init", "-q")
        name = "unreal/CarSim/Content/Data/example.txt"
        oid = git("hash-object", "-w", "--stdin", data=b"fixture").decode()
        checker = check_public.ROOT / "scripts/check_public.py"
        (self.root / "scripts").mkdir()
        shutil.copyfile(checker, self.root / "scripts/check_public.py")
        for mode, expected in (("100644", True), ("120000", False)):
            git("update-index", "--add", "--cacheinfo", f"{mode},{oid},{name}")
            result = subprocess.run([sys.executable, "-B", "scripts/check_public.py", "--staged"],
                                    cwd=self.root, capture_output=True, text=True)
            self.assertEqual(result.returncode == 0, expected, result.stderr)
            if not expected:
                self.assertIn(name, result.stdout + result.stderr)

    def test_content_profiles(self):
        baseline = {"original": "a", "hill": "b"}
        updates = {"summer": {"hill": "c"}, "mini_rally": {"road": "d", "slope": "e"},
                   "forest": {"tree": "f", "bank": "g"}}
        core = dict(baseline, hill="c", road="d", slope="e")
        full = {**core, "../Pond/tree": "f", "../Pond/bank": "g"}
        select = check_content.inventory
        self.assertEqual(select(baseline, updates, baseline, {}, "auto")[0], baseline)
        self.assertEqual(select(baseline, updates, core, {}, "auto")[0], core)
        self.assertEqual(select(baseline, updates, core, updates["forest"], "release")[0], baseline)
        self.assertEqual(select(baseline, updates, baseline, {}, "full")[0], full)
        partial = dict(baseline, hill="bad", road="d")
        expected, _ = select(baseline, updates, partial, {"tree": "f"}, "auto")
        self.assertEqual(expected, full)
        self.assertNotEqual(expected["hill"], partial["hill"])
        self.assertEqual(baseline["hill"], "b")

    def test_content_hashes(self):
        dest = self.root / "Maps"
        dest.mkdir()
        (dest / "notes.txt").write_bytes(b"ignored")
        for suffix in ("umap", "UASSET", "ubulk", "uexp"):
            (dest / ("demo." + suffix)).write_bytes(b"asset")
        expected = {"Maps/demo." + ext: hashlib.sha256(b"asset").hexdigest()
                    for ext in ("umap", "UASSET", "ubulk", "uexp")}
        self.assertEqual(check_content.content_hashes(self.root), expected)
        (dest / "demo.umap").write_bytes(b"changed")
        self.assertNotEqual(check_content.content_hashes(self.root), expected)

    def test_report_sidecars_and_selection(self):
        csv = self.root / "A&B.csv"
        out = self.root / "review.html"
        for suffix in ("", ".physics.csv", ".setups.jsonl"):
            csv.with_name(csv.name + suffix).write_bytes(("fixture" + suffix).encode())
        telemetry_report.build_report(self.root / "A&B.csv.physics.csv", out, 8, 7, 1.5, True, True)
        page = out.read_text(encoding="utf8")
        for src in self.root.glob("A&B*"):
            self.assertIn(base64.b64encode(src.read_bytes()).decode(), page)
        for token in ("A&amp;B.csv", 'data-pick="8"', 'data-compare="7"', 'data-start="1.5"',
                      'data-landing="yes"', 'data-road="yes"'):
            self.assertIn(token, page)

    def test_report_destination(self):
        for dest in (telemetry_report.TEMPLATE, self.root / "bad.csv"):
            with self.assertRaises(ValueError):
                telemetry_report.build_report(self.root / "missing.csv", dest)

    def test_placement_identity(self):
        root = Path(__file__).resolve().parents[1]
        data = Path("unreal/CarSim/Content/Data")
        for file in ("scripts/Test-Venues.ps1", "configs/venues.schema.json",
                     "unreal/CarSim/Config/DefaultGame.ini", data / "shared-assets.json"):
            (self.root / file).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(root / file, self.root / file)
        catalog = json.loads((root / data / "venues.json").read_text(encoding="utf8"))
        route = next(r for venue in catalog["venues"] for r in venue["routes"] if r.get("objects"))
        item = dict(asset=route["objects"][0]["asset"], station_m=5, offset_m=1)

        def validate(offset):
            route["objects"] = [item, dict(item, offset_m=offset, height_m=0, yaw_deg=90)]
            (self.root / data / "venues.json").write_text(json.dumps(catalog), encoding="utf8")
            return subprocess.run(["pwsh", "-NoProfile", "-File", "scripts/Test-Venues.ps1"],
                                  cwd=self.root, capture_output=True, text=True, errors="replace")

        ok = validate(1.25)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        bad = validate(1)
        self.assertNotEqual(bad.returncode, 0)
        self.assertIn("Duplicate placement", bad.stderr)


if __name__ == "__main__":
    unittest.main()
