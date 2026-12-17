"""Two-peer file exchange. Each computer owns one outbox and a local SQLite database."""
from contextlib import closing
from copy import deepcopy
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import sqlite3
import sys
import tempfile
import threading
import uuid

PEERS = ("windows", "macos")
MARKER = "vehicle-lab-sync-v1"
DRIVER = re.compile(r"[0-9]{8}_[0-9]{6}_[0-9]+\.csv")
RECORDING = re.compile(DRIVER.pattern + r"(?:\.physics\.csv|\.setups\.jsonl)?")


def atomic(path, write):
    """Flush a sibling temporary file, then publish by rename on the same volume."""
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".partial-", delete=False) as out:
        tmp = Path(out.name)
        try:
            write(out)
            out.flush()
            os.fsync(out.fileno())
            out.close()
            os.replace(tmp, path)
        finally:
            out.close()
            tmp.unlink(missing_ok=True)


def encode(value):
    return json.dumps(value, sort_keys=True, allow_nan=False, separators=(",", ":")).encode()


def pair(db, root, peer):
    root = root.expanduser().resolve(strict=True)
    marker = (root / MARKER).read_text().strip()
    if peer not in PEERS or not re.fullmatch("[0-9a-f]{32}", marker):
        raise ValueError("Invalid sync folder")
    path = db.parent / "pairing.json"
    data = dict(folder=str(root), peer=peer, marker=marker, device=uuid.uuid4().hex)
    if path.exists():
        old = json.loads(path.read_bytes())
        if (marker, peer) != (old["marker"], old["peer"]):
            raise ValueError("Already paired to a different folder or device role")
        data["device"] = old["device"]
    state = root / peer / "state.json"
    if state.exists() and json.loads(state.read_bytes())["device"] != data["device"]:
        raise ValueError("This device role already belongs to another installation")
    atomic(path, lambda out: out.write(encode(data)))


def find_root(config):
    # Never create a replacement mount when the Mac is offline.
    saved = Path(config["folder"])
    try:
        if (saved / MARKER).read_text().strip() == config["marker"]:
            return saved
    except OSError:
        pass
    candidates = []
    if sys.platform == "darwin":
        for volume in Path("/Volumes").iterdir():
            candidates.extend([volume / "dev/vehicle-lab-sync", volume / "vehicle-lab-sync"])
    for path in candidates:
        try:
            if (path / MARKER).read_text().strip() == config["marker"]:
                return path
        except OSError:
            continue
    raise OSError("Sync folder offline. Reconnect the dev mount.")


def translate(note, peer, publish):
    # Only use bare session names for this device's own logs.
    note = deepcopy(note)
    if note:
        for link in note["links"]:
            name = link["file"]
            if publish and RECORDING.fullmatch(name):
                link["file"] = peer + "--" + name
            elif not publish:
                link["file"] = name.removeprefix(peer + "--")
    return note


def merge(left, right):
    """Compare two device counters per note. A null document is a deletion."""
    result = {}
    conflicts = {}
    for key in left.keys() | right.keys():
        a, b = left.get(key), right.get(key)
        if not a or not b or a == b:
            result[key] = a or b
            continue
        x, y = a["clock"], b["clock"]
        maximum = list(map(max, x, y))
        if maximum == x and x != y:
            result[key] = a
        elif maximum == y and x != y:
            result[key] = b
        else:
            # Concurrent edits are independent of clock skew. Both peers make
            # the same choice. An edit wins over a concurrent delete.
            choices = sorted((a, b), key=lambda r: (r["note"] is not None, encode(r)))
            other, keep = choices
            result[key] = dict(clock=maximum, note=keep["note"])
            if other["note"] and other["note"] != keep["note"]:
                copy = deepcopy(other["note"])
                cid = "conflict-" + hashlib.sha256(encode(other)).hexdigest()
                copy.update(id=cid, subject=("[Conflict] " + copy["subject"])[:160])
                conflicts[cid] = dict(clock=maximum, note=copy)
    for key, value in conflicts.items():
        result.setdefault(key, value)
    return result


def sync_notes(db, peer, remote, valid):
    for key, record in remote.items():
        clock, note = record["clock"], record["note"]
        if (not isinstance(clock, list) or len(clock) != 2 or
                any(type(v) is not int or v < 0 for v in clock) or
                (note is not None and (not valid(note) or note["id"] != key))):
            raise ValueError("Invalid note in shared snapshot")
    with closing(sqlite3.connect(db)) as con, con:
        con.execute("BEGIN IMMEDIATE")
        con.execute("CREATE TABLE IF NOT EXISTS sync_notes (id TEXT PRIMARY KEY, record TEXT NOT NULL)")
        local = {k: json.loads(v) for k, v in con.execute("SELECT id, record FROM sync_notes")}
        current = {k: translate(json.loads(v), peer, True)
                   for k, v in con.execute("SELECT id, document FROM race_notes")}
        for key in current.keys() | local.keys():
            row = local.setdefault(key, dict(clock=[0, 0], note=None))
            if current.get(key) != row["note"]:
                row["clock"][PEERS.index(peer)] += 1
                row["note"] = current.get(key)
        merged = merge(local, remote)
        changed = False
        for key, row in merged.items():
            note = row["note"]
            if note != current.get(key):
                changed = True
                if note is None:
                    con.execute("DELETE FROM race_notes WHERE id=?", (key,))
                else:
                    con.execute("INSERT OR REPLACE INTO race_notes VALUES (?,?)",
                                (key, encode(translate(note, peer, False)).decode()))
            con.execute("INSERT OR REPLACE INTO sync_notes VALUES (?,?)", (key, encode(row).decode()))
        if changed:
            if not con.execute("UPDATE notebook_state SET version=version+1").rowcount:
                con.execute("INSERT INTO notebook_state VALUES (1)")
    return merged


def signature(path):
    st = path.stat()
    return [st.st_size, st.st_mtime_ns]


def transfer(source, target, expected=None):
    if source.is_symlink() or target.is_symlink():
        raise ValueError("Linked recordings are unsupported")
    before = signature(source)
    digest = hashlib.sha256()

    def write(out):
        last = b""
        with source.open("rb") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
                out.write(block)
                last = block[-1:]
        if signature(source) != before or last != b"\n":
            raise OSError("Recording still being written")
        if expected and digest.hexdigest() != expected:
            raise OSError("Recording checksum mismatch")

    atomic(target, write)
    return dict(signature=before, published=signature(target), sha256=digest.hexdigest())


def snapshot(folder):
    path = folder / "state.json"
    if path.is_symlink():
        raise ValueError("Linked sync snapshots are unsupported")
    try:
        data = json.loads(path.read_bytes())
    except FileNotFoundError:
        return dict(files={}, notes={})
    if data["format"] != MARKER or data["peer"] != folder.name:
        raise ValueError("Incompatible sync snapshot")
    return data


class Sync:
    def __init__(self, db, logs, valid):
        self.db, self.logs, self.valid = db, logs, valid
        self.config = json.loads((db.parent / "pairing.json").read_bytes())
        self.peer = self.config["peer"]
        self.other = PEERS[1 - PEERS.index(self.peer)]
        self.cache = db.parent / "Imports" / self.other
        self.busy = threading.Lock()
        self.status = {"state": "Manual sync ready", "peer": self.peer}

    def exchange(self):
        root = find_root(self.config)
        own, remote = root / self.peer, root / self.other
        if own.is_symlink() or remote.is_symlink():
            raise ValueError("Linked sync directories are unsupported")
        own.mkdir(exist_ok=True)
        receipt = self.cache / "received.json"
        if self.cache.is_symlink() or receipt.is_symlink():
            raise ValueError("Linked sync receipts are unsupported")
        self.cache.mkdir(parents=True, exist_ok=True)
        previous, incoming = snapshot(own), snapshot(remote)
        if previous.get("device", self.config["device"]) != self.config["device"]:
            raise ValueError("Device identity mismatch")
        notes = sync_notes(self.db, self.peer, incoming["notes"], self.valid)
        files = previous["files"].copy()
        pending = 0
        for path in self.logs.glob("*.csv*"):
            if not RECORDING.fullmatch(path.name) or path.is_symlink() or not path.is_file():
                continue
            target = own / path.name
            try:
                sig = signature(path)
                if not sig[0]:
                    continue
                if (files.get(path.name, {}).get("signature") != sig or not target.is_file()
                        or files[path.name].get("published") != signature(target)):
                    files[path.name] = transfer(path, target)
            except OSError:
                pending += 1
        result = dict(format=MARKER, peer=self.peer, device=self.config["device"], files=files, notes=notes)
        if result != previous:
            atomic(own / "state.json", lambda out: out.write(encode(result)))
        received = json.loads(receipt.read_bytes()) if receipt.exists() else {}
        for name, meta in incoming["files"].items():
            if not RECORDING.fullmatch(name):
                raise ValueError("Invalid recording name")
            path = self.cache / name
            try:
                if (not path.is_file() or received.get(name) != [meta["sha256"], signature(path)]):
                    transfer(remote / name, path, meta["sha256"])
                    received[name] = [meta["sha256"], signature(path)]
            except OSError:
                pending += 1
        atomic(receipt, lambda out: out.write(encode(received)))
        return dict(state="Incomplete" if pending else "Complete", pending=pending,
                    sent=sum(bool(DRIVER.fullmatch(k)) for k in files),
                    received=sum(bool(DRIVER.fullmatch(k)) for k in received),
                    notes=sum(r["note"] is not None for r in notes.values()),
                    time=datetime.now(timezone.utc).isoformat())

    def once(self):
        self.status = dict(state="Syncing", peer=self.peer)
        try:
            # Serialize local workers without holding the live notebook over SMB.
            with closing(sqlite3.connect(self.db.parent / "worker.sqlite3", timeout=0)) as lock:
                try:
                    lock.execute("BEGIN IMMEDIATE")
                except sqlite3.OperationalError as exc:
                    if "locked" not in str(exc).lower():
                        raise
                    self.status = dict(state="Sync already running", peer=self.peer)
                    return self.status
                self.status = dict(self.exchange(), peer=self.peer)
        except (OSError, sqlite3.Error, ValueError, KeyError, TypeError, AttributeError) as exc:
            self.status = dict(state="Offline or unavailable", peer=self.peer, error=str(exc))
        return self.status

    def request(self):
        """Start exactly one user-requested exchange. Never queue a second run."""
        if not self.busy.acquire(blocking=False):
            return False
        self.status = dict(state="Syncing", peer=self.peer)

        def run():
            try:
                self.once()
            finally:
                self.busy.release()

        threading.Thread(target=run, daemon=True).start()
        return True
