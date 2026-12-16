"""Notebook persistence and loopback checks without a game installation."""
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch
import notebook as app
from http.client import HTTPConnection

from notebook import FORMAT, Handler, ThreadingHTTPServer, notebook, wheel_profile


class NotebookTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.db = self.folder / "notes.sqlite3"
        self.note = dict(id="sample", created="2026-12-15", updated="2026-12-15", kind="Simulator",
                         subject="Check controls", changes="", result="", verdict="Untested", buildLabel="",
                         links=[dict(file="drive.csv", key="1/0/0/hill", time_s=1, step=None,
                                     speed_kmh=60, revision=1, lap=0, metadata=dict(
                                         sim_version="0.24.0", setup={"car": "Lab"},
                                         controls={"wheel_profile": {"lockPercent": 75}}))])

    def test_snapshots_transactions_and_conflicts(self):
        data = dict(format=FORMAT, version=0, notes=[self.note])
        self.assertEqual(notebook(self.db, data), {"version": 1})
        self.assertIsNone(notebook(self.db, dict(data, notes=[])))
        for bad in ([self.note, self.note], [dict(self.note, links=[{}])], [None]):
            with self.assertRaises(ValueError):
                notebook(self.db, dict(data, version=1, notes=bad))
        saved = notebook(self.db)
        self.assertEqual(saved["notes"], [self.note])
        notebook(self.db, dict(saved, notes=[]))
        self.assertEqual(notebook(self.db)["notes"], [])

    def test_platform_paths_and_private_viewer(self):
        with patch.object(app.sys, "platform", "darwin"), patch.object(Path, "home", return_value=self.folder):
            self.assertEqual(app.default_saved(), self.folder / "Library/Application Support/Epic/CarSim/Saved")
        with patch.object(app.sys, "platform", "win32"), patch.object(app.os, "environ", {"LOCALAPPDATA": str(self.folder)}):
            self.assertEqual(app.default_saved(), self.folder / "CarSim/Saved")
        from telemetry_report import TEMPLATE, build_report
        self.assertEqual(TEMPLATE, app.VIEWER)
        csv = self.folder / "session.csv"
        csv.write_text("sample")
        report = self.folder / "report.html"
        build_report(csv, report, wheel=True)
        page = report.read_text(encoding="utf8")
        for marker in (FORMAT, 'data-wheel="yes"', 'Feedback:', 'Support:', 'id="capture"'):
            self.assertIn(marker, page)
        self.assertNotIn('data-notebook="sqlite"', page)
        self.assertIn('id="replayScene"', page)
        self.assertIn('id="clipMarker"', page)
        self.assertIn("media-src blob:; connect-src 'none'", page)

    def test_wheel_preference(self):
        active = self.folder / "active.txt"
        active.write_text("off")
        self.assertEqual(wheel_profile(self.folder), {"wheel_enabled": False})
        active.write_text("A" * 32 + ":")
        (self.folder / ("A" * 32 + "_.json")).write_text('{"forcePercent":25}', encoding="utf-16")
        self.assertEqual(wheel_profile(self.folder)["wheel_profile"]["forcePercent"], 25)
        active.write_text("../other:")
        self.assertIsNone(wheel_profile(self.folder))

    def test_local_api(self):
        file = "20261215_102030_55.csv"
        (self.folder / file).write_text("recording")
        (self.folder / "private.csv").write_text("unrelated")
        with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
            server.logs, server.db = self.folder, self.db
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                def request(path, method="GET", body=None, **headers):
                    conn = HTTPConnection(*server.server_address, timeout=5)
                    try:
                        conn.request(method, path, body, headers)
                        response = conn.getresponse()
                        return response.status, response.read()
                    finally:
                        conn.close()

                self.assertIn(b'<body data-notebook="sqlite">', request("/")[1])
                self.assertEqual(json.loads(request("/api/library")[1])["files"], [file])
                self.assertEqual(request("/api/log/" + file), (200, b"recording"))
                self.assertEqual(request("/api/log/../notes.sqlite3")[0], 404)
                self.assertEqual(request("/api/notes", Origin="https://example.org")[0], 403)
                self.assertEqual(request("/api/notes", Host="example.org")[0], 403)
                data = json.dumps(dict(format=FORMAT, version=0, notes=[self.note]))
                for code in (200, 409):
                    self.assertEqual(request("/api/notes", "PUT", data, **{"Content-Type": "application/json"})[0], code)
                self.assertEqual(json.loads(request("/api/notes")[1])["notes"], [self.note])
            finally:
                server.shutdown()


if __name__ == "__main__":
    unittest.main()
