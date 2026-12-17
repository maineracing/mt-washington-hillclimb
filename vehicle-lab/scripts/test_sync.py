"""Synthetic two-computer sync with independent SQLite databases and one mount."""
import json
import sqlite3
from contextlib import closing
from pathlib import Path
import tempfile
import threading
import unittest
from http.client import HTTPConnection
from unittest.mock import patch

import notebook as app
from lab_sync import MARKER, Sync, pair

NAME = "20261215_123456_123.csv"


class TestManualSync(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        # Match pair() when macOS exposes the temporary directory through /var.
        self.root = Path(tmp.name).resolve(strict=True)
        self.share = self.root / "share"
        self.share.mkdir()
        (self.share / MARKER).write_text("1" * 32)
        self.win, self.mac = [self.peer(name) for name in ("windows", "macos")]

    def peer(self, name):
        folder = self.root / name
        logs = folder / "Telemetry"
        logs.mkdir(parents=True)
        db = folder / "notes.sqlite3"
        app.notebook(db)
        pair(db, self.share, name)
        return Sync(db, logs, app.valid_note)

    def note(self, kind="Setup", file=NAME):
        return dict(id="abc", kind="Simulator", created="2026-12-15", updated="2026-12-15",
                    verdict="Untested", subject=kind, changes="", result="", buildLabel="",
                    links=[dict(file=file, key="1/0/0/hill", step=None, time_s=0, speed_kmh=65,
                                lap=0, revision=1, metadata=dict(setup=dict(car="Lab")))])

    def save(self, device, *notes):
        data = app.notebook(device.db)
        data["notes"] = list(notes)
        self.assertIsNotNone(app.notebook(device.db, data))

    def sync(self, *devices):
        for device in devices:
            status = device.once()
            self.assertEqual(status["state"], "Complete", status)

    def test_worker_busy(self):
        with closing(sqlite3.connect(self.win.db.parent / "worker.sqlite3")) as worker:
            worker.execute("BEGIN IMMEDIATE")
            self.assertEqual(self.win.once()["state"], "Sync already running")
        self.sync(self.win)

    def test_linked_metadata(self):
        with patch.object(Path, "is_symlink", lambda path: path == self.win.cache):
            with self.assertRaisesRegex(ValueError, "Linked sync receipts"):
                self.win.exchange()
        self.assertFalse(self.win.cache.exists())
        for linked, reason in ((self.share / self.mac.peer / "state.json", "Linked sync snapshots"),
                               (self.win.cache / "received.json", "Linked sync receipts")):
            with self.subTest(file=linked.name), patch.object(Path, "is_symlink", lambda path: path == linked):
                with self.assertRaisesRegex(ValueError, reason):
                    self.win.exchange()

    def test_roundtrip(self):
        for device in self.win, self.mac:
            for suffix in ("", ".physics.csv", ".setups.jsonl"):
                (device.logs / (NAME + suffix)).write_text(device.peer + suffix + "\n")
            (device.logs / "secret.csv").write_text("private\n")
            (device.logs / "report.html").write_text("private\n")
        self.save(self.win, self.note())
        self.sync(self.win, self.mac)
        old = app.notebook(self.mac.db)
        self.assertEqual(old["notes"][0]["links"][0]["file"], "windows--" + NAME)
        self.save(self.mac, self.note("Mac edit", "windows--" + NAME))
        self.sync(self.mac, self.win)
        self.assertEqual(app.notebook(self.win.db)["notes"], [self.note("Mac edit")])
        for d in self.win, self.mac:
            for suffix in ("", ".physics.csv", ".setups.jsonl"):
                self.assertEqual((d.cache / (NAME + suffix)).read_text(), d.other + suffix + "\n")
                self.assertEqual((d.logs / (NAME + suffix)).read_text(), d.peer + suffix + "\n")
        self.assertFalse(list(self.share.rglob("*.sqlite*")))
        self.assertFalse(list(self.share.rglob("secret.csv")))
        self.assertFalse(list(self.share.rglob("*.html")))
        stamp = (self.win.cache / NAME).stat().st_mtime_ns
        self.sync(self.win)
        self.assertEqual(stamp, (self.win.cache / NAME).stat().st_mtime_ns)
        self.save(self.mac)
        self.sync(self.mac, self.win, self.mac)
        self.assertEqual(app.notebook(self.win.db)["notes"], [])
        self.assertIsNone(app.notebook(self.mac.db, old))

    def test_simultaneous_offline_edits(self):
        self.save(self.win, self.note())
        self.sync(self.win, self.mac)
        self.save(self.win, self.note("Windows edit"))
        self.save(self.mac, self.note("Mac edit", "windows--" + NAME))
        self.sync(self.win, self.mac, self.win, self.mac, self.win)
        for d in self.win, self.mac:
            notes = app.notebook(d.db)["notes"]
            self.assertEqual(len(notes), 2)
            self.assertEqual({n["subject"].removeprefix("[Conflict] ") for n in notes},
                             {"Windows edit", "Mac edit"})
            self.assertEqual(sum(n["subject"].startswith("[Conflict]") for n in notes), 1)

    def test_partial_and_corrupt_files_and_offline(self):
        f = self.win.logs / NAME
        f.write_bytes(b"partial")
        self.assertEqual(self.win.once()["pending"], 1)
        f.write_bytes(b"first\n")
        self.sync(self.win, self.mac)
        f.write_bytes(b"first\nsecond\n")
        self.sync(self.win)
        (self.share / "windows" / NAME).write_bytes(b"incorrect!!!\n")
        self.assertEqual(self.mac.once()["pending"], 1)
        self.assertEqual((self.mac.cache / NAME).read_bytes(), b"first\n")
        self.sync(self.win, self.mac)
        self.assertEqual((self.mac.cache / NAME).read_bytes(), f.read_bytes())
        (self.share / MARKER).write_text("2" * 32)
        with patch("lab_sync.sys.platform", "win32"):
            self.assertIn("error", self.mac.once())
        self.assertEqual((self.mac.cache / NAME).read_bytes(), f.read_bytes())

    def test_only_explicit_post_transfers(self):
        (self.mac.logs / NAME).write_bytes(b"mac\n")
        self.sync(self.mac)
        with app.ThreadingHTTPServer(("127.0.0.1", 0), app.Handler) as server:
            server.db, server.logs, server.sync = self.win.db, self.win.logs, self.win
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
                data = app.notebook(self.win.db)
                data["notes"] = [self.note()]
                self.assertEqual(request("/api/notes", "PUT", json.dumps(data),
                                         **{"Content-Type": "application/json"})[0], 200)
                self.assertEqual(request("/api/sync")[0], 200)
                self.assertEqual(request("/api/sync", "POST")[0], 403)
                self.assertEqual(request("/api/sync", "POST", **{"X-Sync": "now", "Origin": "https://example.org"})[0], 403)
                self.assertFalse((self.share / "windows").exists())
                self.assertEqual(request("/api/sync", "POST", **{"X-Sync": "now"})[0], 200)
                self.assertTrue(self.win.busy.acquire(timeout=5))
                self.win.busy.release()
                self.assertEqual(self.win.status["state"], "Complete")
                self.assertEqual(request("/api/log/macos--" + NAME), (200, b"mac\n"))
                self.assertEqual(json.loads(request("/api/library")[1])["localFiles"], [])
                self.assertEqual(request("/api/log/macos--../notes.sqlite3")[0], 404)
            finally:
                server.shutdown()


if __name__ == "__main__":
    unittest.main()
