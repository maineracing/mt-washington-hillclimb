# Vehicle Lab race notebook

Optional desktop companion for compatible CarSim CSV recordings. Run these
commands from vehicle-lab. The simulator builds independently. Recording
controls and available channels vary by simulator version. Use an existing
recording if your build lacks the Telemetry menu.

## Start

Use Python 3.9 or newer with SQLite. No package installation is required.

* On Windows, double-click **Open Race Notebook.cmd** or run `python -B scripts/notebook.py`.
* On macOS, double-click **Open Race Notebook.command** or run `python3 -B scripts/notebook.py` in Terminal.

Leave the terminal open and visit [the local app](http://127.0.0.1:8149/). Stop with Ctrl+C. Pull updates with `git pull --ff-only` from this checkout on each computer.

| Platform | Default CarSim Saved directory |
| --- | --- |
| Windows | `%LOCALAPPDATA%\CarSim\Saved` |
| macOS | `~/Library/Application Support/Epic/CarSim/Saved` |

The app reads the Telemetry subfolder and uses Notebook/notes.sqlite3 under Saved. For an editor or custom install, check **Controls → Log Folder** in the game. Override the directory with `--logs "/path/to/Saved/Telemetry"`. Use `--db "/path/to/notes.sqlite3"` for a different database.

## Capture and share

Drive, then press **Page Down** or choose **Telemetry** in the game to flush the recording. Return to this app and click **Capture latest setup**. The game’s own report is separate. See the [telemetry and notebook guide](docs/telemetry.md) for comparisons, control settings, and the local API. Windows wheel channels require a recording containing them.

## Manual sync between Windows and Mac

Use the private dev mount as a shared mailbox. Windows only needs its local folder. No inbound connection to the Mac is needed. Both notebooks use local SQLite files. Nothing transfers on startup, on save, on a timer, or when closing the app.

### One-time setup

Already paired? Use the normal launcher. Keep the local Notebook folder,
including pairing.json and notes.sqlite3, together. Switching source checkouts
requires no data migration. Never commit this folder or use a public share.

For a new pair, create an access-controlled folder called vehicle-lab-sync
outside all checkouts, writable by both users. With Python 3.9+ run this
once inside the empty folder to create its identity marker (python3 on Mac).

    python -c "import pathlib,uuid; pathlib.Path('vehicle-lab-sync-v1').open('x').write(uuid.uuid4().hex)"

On each machine run the following from vehicle-lab, substituting the actual
shared directory or mount path. Use python3 on Mac.

    python -B scripts/notebook.py --connect "/path/to/vehicle-lab-sync" --pair-only

One Windows and one Mac installation can pair. The marker identifies the
folder. Access depends on share permissions. The app adds no encryption.
The optional Mac installer copies the app to Application Support and pairs
it when run with the mounted path as its first argument. Launching directly
from this checkout keeps the app current after a pull.

### Each transfer

1. On the driving computer, flush the logs with **Telemetry** or exit the simulator normally. Save your notes in this app. Click **Sync now** and wait for the completion time. The first sync publishes all existing simulator-named driver CSV, physics CSV and setup JSONL files, plus saved notes including setup or control snapshots. Later syncs copy changed files. HTML reports, unrelated files and the live database stay local.
2. On the reviewing computer, mount the Windows dev folder if using the Mac. Click **Sync now**. Each click sends local changes and receives what the other computer already shared. The two apps can run at different times. The Windows computer must be reachable while the Mac syncs.
3. Open a session marked **Windows** or **Mac**, or click **View telemetry** on a synced note. **Capture latest setup** uses local drives only. To annotate a remote drive, open it and use **Link current runs**. For the reverse transfer, click on the Mac first, then on Windows.

If the share is offline, continue working locally. Click again after reconnecting or after a pending recording has finished writing. The app keeps received files under Notebook/Imports, separate from simulator files. Recordings are retained even when an original is removed. Same-name recordings from the two computers remain distinct. The existing viewer limit is 128 MiB per file.

Note deletions propagate on sync. Concurrent edits produce a separate **[Conflict]** note. An edit wins over a simultaneous deletion. Use **Export JSON** before large edits or as a separate backup. A standalone HTML report needs **Export JSON** followed by **Import JSON** into the app before those notes can sync.

For manual command-line use, add `--sync-once` to the notebook command. Use `--no-sync` to disable the feature. Custom log or database paths do not sync. Git only shares the application code. Never commit recordings or the sync folder.

## Checks

The shared viewer source is [web/telemetry.html](web/telemetry.html). Edit it here and run
`python -B scripts/build_viewer.py` from the repository root to refresh the standalone
Unreal copy. The generator omits marked companion sections. Both copies work
independently. CI runs the generator with `--check` to catch drift.

From vehicle-lab run the following commands. Substitute `python` for `python3` on Windows. Use Node.js 24+ for the viewer model test.

```sh
python3 -B scripts/test_notebook.py
python3 -B scripts/test_sync.py
node scripts/test_telemetry.mjs
sh -n "Open Race Notebook.command"
sh -n "Connect Mac.command"
```

See [video and replay](docs/drive-review.md) and [impact markers](docs/impact-telemetry.md). Run python -B scripts/test_drive_review.py with a local Chromium browser for a synthetic video check.
