"""Local Vehicle Lab notebook and read-only telemetry library. Python 3.9+."""
import argparse
from contextlib import closing
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import sqlite3
import sys
import webbrowser
from telemetry_report import TEMPLATE as VIEWER, viewer_page
from lab_sync import DRIVER, RECORDING, Sync, pair

FORMAT = "vehicle-lab-notes-v1"
LOG = DRIVER
LIMIT = 16 * 1024 * 1024


def default_saved():
    if sys.platform == "win32":
        return Path(os.environ["LOCALAPPDATA"]) / "CarSim/Saved"
    return Path.home() / "Library/Application Support/Epic/CarSim/Saved" if sys.platform == "darwin" else Path.home() / ".config/Epic/CarSim/Saved"


def read_text(path):
    raw = path.read_bytes()
    return raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")


def wheel_profile(folder):
    """A present-day preference, never attributed to a historical run."""
    try:
        active = read_text(folder / "active.txt").strip()
        if active == "off":
            return {"wheel_enabled": False}
        if re.fullmatch(r"[\da-fA-F]{32}:(?:[\da-fA-F]{32})?", active):
            path = folder / (active.replace(":", "_") + ".json")
            if not path.is_symlink():
                profile = json.loads(read_text(path))
                return {"wheel_enabled": True, "wheel_profile": profile}
    except (OSError, ValueError):
        pass
    return None


def valid_link(link):
    return (isinstance(link, dict) and isinstance(link.get("metadata"), dict)
            and isinstance(link.get("file"), str) and isinstance(link.get("key"), str)
            and all(type(link.get(k)) in (float, int) for k in ("time_s", "speed_kmh", "revision", "lap"))
            and "step" in link and (link["step"] is None or type(link["step"]) in (float, int)))


def valid_note(n):
    fields = ("id", "created", "updated", "kind", "subject", "buildLabel", "changes", "result", "verdict")
    if not isinstance(n, dict) or not all(isinstance(n.get(k), str) for k in fields):
        return False
    for key in ("created", "updated"):
        datetime.fromisoformat(n[key].removesuffix("Z"))
    return (n["id"] and n["subject"].strip() and isinstance(n.get("links"), list)
            and len(n["links"]) <= 2 and all(map(valid_link, n["links"])))


def notebook(db, data=None):
    with closing(sqlite3.connect(db)) as con, con:
        con.execute("CREATE TABLE IF NOT EXISTS race_notes (id TEXT PRIMARY KEY, document TEXT NOT NULL)")
        con.execute("BEGIN IMMEDIATE" if data is not None else "BEGIN")
        con.execute("CREATE TABLE IF NOT EXISTS notebook_state (version INTEGER NOT NULL)")
        current = con.execute("SELECT version FROM notebook_state").fetchone()
        version = current[0] if current else 0
        if data is None:
            return dict(format=FORMAT, version=version,
                        notes=[json.loads(r[0]) for r in con.execute("SELECT document FROM race_notes")])
        if not isinstance(data, dict) or data.get("format") != FORMAT or not isinstance(data.get("notes"), list):
            raise ValueError
        if data.get("version") != version:
            return None
        rows = data["notes"]
        if not all(map(valid_note, rows)) or len({n["id"] for n in rows}) != len(rows):
            raise ValueError
        existing = dict(con.execute("SELECT id, document FROM race_notes"))
        incoming = {n["id"]: json.dumps(n, allow_nan=False) for n in rows}
        con.executemany("DELETE FROM race_notes WHERE id=?", ((k,) for k in existing.keys() - incoming.keys()))
        con.executemany("INSERT OR REPLACE INTO race_notes VALUES (?,?)",
                        ((k, v) for k, v in incoming.items() if existing.get(k) != v))
        con.execute("UPDATE notebook_state SET version=?" if current else "INSERT INTO notebook_state VALUES (?)",
                    (version + 1,))
        return {"version": version + 1}


class Handler(BaseHTTPRequestHandler):
    def allowed(self):
        host = "127.0.0.1:%d" % self.server.server_port
        return (self.headers.get("Host") == host and self.headers.get("Origin", "http://" + host) == "http://" + host
                and self.headers.get("Sec-Fetch-Site", "none") in ("none", "same-origin"))

    def reply(self, data, mime="application/json"):
        if not isinstance(data, bytes):
            data = json.dumps(data, allow_nan=False).encode()
        self.reply_headers(len(data), mime)
        self.wfile.write(data)

    def reply_headers(self, length, mime):
        self.send_response(200)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(length))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("X-Frame-Options", "DENY")
        self.end_headers()

    def stream_log(self, path):
        with path.open("rb") as stream:
            remaining = os.fstat(stream.fileno()).st_size
            if remaining > 128 * 1024 * 1024:
                return self.send_error(413)
            self.reply_headers(remaining, "text/plain")
            # Stop at the original length even if the simulator appends samples.
            try:
                while remaining:
                    block = stream.read(min(remaining, 256 * 1024))
                    if not block:
                        self.close_connection = True
                        break
                    self.wfile.write(block)
                    remaining -= len(block)
            except OSError:
                self.close_connection = True

    def do_GET(self):
        if not self.allowed():
            return self.send_error(403)
        folder = self.server.logs
        sync = getattr(self.server, "sync", None)
        try:
            if self.path == "/":
                page = viewer_page().replace('<body>', '<body data-notebook="sqlite">')
                return self.reply(page.replace("connect-src 'none'", "connect-src 'self'").encode(), "text/html")
            if self.path == "/api/sync":
                return self.reply(sync.status if sync else {"state": "Local only"})
            if self.path == "/api/notes":
                return self.reply(notebook(self.server.db))
            if self.path == "/api/library":
                files = sorted((p.name for p in folder.glob("*.csv") if LOG.fullmatch(p.name)
                                and not p.is_symlink() and p.is_file()), reverse=True)
                local = files.copy()
                if sync:
                    files.extend(sync.other + "--" + p.name for p in sync.cache.glob("*.csv")
                                 if LOG.fullmatch(p.name) and not p.is_symlink() and p.is_file())
                    files.sort(key=lambda name: name.split("--")[-1], reverse=True)
                return self.reply({"files": files, "localFiles": local,
                                   "currentWheel": wheel_profile(folder.parent / "Wheel")})
            if self.path.startswith("/api/log/"):
                name = self.path[len("/api/log/"):]
                if sync and name.startswith(sync.other + "--"):
                    folder = sync.cache
                    name = name.split("--", 1)[1]
                if RECORDING.fullmatch(name):
                    path = folder / name
                    if path.is_file() and not path.is_symlink():
                        return self.stream_log(path)
            self.send_error(404)
        except (OSError, sqlite3.Error, ValueError):
            self.send_error(500)

    def do_POST(self):
        sync = getattr(self.server, "sync", None)
        if not self.allowed() or self.path != "/api/sync" or not sync or self.headers.get("X-Sync") != "now":
            return self.send_error(403)
        self.reply({"started": sync.request()})

    def do_PUT(self):
        if not self.allowed() or self.path != "/api/notes" or self.headers.get_content_type() != "application/json":
            return self.send_error(403)
        try:
            size = int(self.headers.get("Content-Length", 0))
            if not 0 < size <= LIMIT:
                return self.send_error(413)
            result = notebook(self.server.db, json.loads(self.rfile.read(size)))
            if result is None:
                return self.send_error(409)
            self.reply(result)
        except (ValueError, RecursionError):
            self.send_error(400)
        except sqlite3.Error:
            self.send_error(500)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--logs", type=Path, default=default_saved() / "Telemetry")
    parser.add_argument("--db", type=Path, default=default_saved() / "Notebook/notes.sqlite3")
    parser.add_argument("--port", type=int, default=8149)
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--connect", type=Path, help="Pair this notebook with a trusted Vehicle Lab sync folder")
    parser.add_argument("--no-sync", action="store_true", help="Open without connecting to the shared folder")
    parser.add_argument("--pair-only", action="store_true", help="Save pairing without transferring data or starting the server")
    parser.add_argument("--sync-once", action="store_true", help="Exchange data then exit")
    args = parser.parse_args()
    args.db.parent.mkdir(parents=True, exist_ok=True)
    notebook(args.db)
    custom = args.db != default_saved() / "Notebook/notes.sqlite3" or args.logs != default_saved() / "Telemetry"
    if args.connect and (args.no_sync or custom):
        parser.error("Pair only the default notebook and recording folder")
    if args.connect:
        peer = {"win32": "windows", "darwin": "macos"}.get(sys.platform)
        pair(args.db, args.connect, peer)
    sync = None
    if not args.no_sync and not custom and (args.db.parent / "pairing.json").exists():
        sync = Sync(args.db, args.logs, valid_note)
    if args.pair_only:
        if not args.connect:
            parser.error("--pair-only requires --connect")
        print("Manual sync configured. No data transferred.")
        return 0
    if args.sync_once:
        if not sync:
            parser.error("Connect a sync folder first")
        status = sync.once()
        print(status)
        return int(status["state"] != "Complete")
    with ThreadingHTTPServer(("127.0.0.1", args.port), Handler) as server:
        server.logs, server.db = args.logs, args.db
        server.sync = sync
        url = f"http://127.0.0.1:{server.server_port}/"
        print(f"{url}\nLogs: {server.logs}\nDatabase: {server.db}\nCtrl+C to stop.", flush=True)
        if not args.no_browser:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    sys.exit(main())
