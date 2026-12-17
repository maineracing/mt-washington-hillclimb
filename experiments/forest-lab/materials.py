"""Per-route color and normal materials. Keep the original road contact fields."""
from pathlib import Path
import sys
import unreal as ue

project = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
sys.path.insert(0, str(project.parents[1] / "experiments/shag-pond"))
from pond_materials import build

build("Loop")
build("Morton")
