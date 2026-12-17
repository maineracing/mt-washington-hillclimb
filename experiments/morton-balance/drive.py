"""Entry point for the shared Morton replay, with a separate local output tree."""
from functools import partial
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "morton"))
from morton_drive import batch as run_batch, frames, lerp, main, read, root, run, script

base = root / "local" / "morton-balance"
batch = partial(run_batch, base)

if __name__ == "__main__":
    main(base)
