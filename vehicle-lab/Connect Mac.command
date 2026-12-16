#!/bin/sh
set -eu
cd "$(dirname "$0")"
if ! command -v python3 >/dev/null 2>&1 || ! python3 -c 'import sys; sys.exit(sys.version_info < (3, 9))'; then
    echo "Install Python 3.9 or newer, then reopen this launcher." >&2
    exit 1
fi
# Run locally so an unmounted share cannot take down the notebook.
dest="$HOME/Library/Application Support/Vehicle Lab Pro"
share="${1:-$PWD/../../vehicle-lab-sync}"
if [ ! -f "$share/vehicle-lab-sync-v1" ]; then
    echo "Pass the path to vehicle-lab-sync." >&2
    exit 1
fi
mkdir -p "$dest/scripts" "$dest/web"
cp scripts/notebook.py scripts/lab_sync.py scripts/telemetry_report.py "$dest/scripts/"
cp web/telemetry.html web/replay.js web/drive_review.js "$dest/web/"
cp "Open Race Notebook.command" "$dest/"
chmod +x "$dest/Open Race Notebook.command"
cd "$dest"
exec python3 -B scripts/notebook.py --connect "$share"
