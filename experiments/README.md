# Simulator experiments

Run from the repository root with Python 3.9+ on Windows. Scripts keep outputs
in your home directory under VehicleLabExperiments/local. Do not put personal
recordings, command traces, screenshots, rendered reports or logs in Git.
Back up the output separately. Never run a script against a live profile.

## Integrated build

Use the standard packaged game under builds/windows. No sibling source tree
is needed. The garage car selector cycles through the 670 HP, Rally 360,
Street 271 and Lab configurations. The Dynamics Pad keeps its Lab model.
The generic road models reuse the existing visuals. Their power curves,
springs and grip values are simulation assumptions, not measured handling.
Use -CarModel=rally360 or -CarModel=street271 for a single launch.

Start in the garage and press 6 for the surface lanes. Run automated tests
from PowerShell using a temporary user directory per case.

    ./platforms/windows/Test-Drive.ps1 -Packaged -Tests car_selection,surfaces,surfacepower,surfaceturn
    python -B experiments/surface-lab/repeat.py

The repeat tool runs three trials and opens a comparison. To check a generated
report, pass its absolute HTML path to node experiments/surface-lab/test_report.mjs.

Morton Cutoff and Shag Pond use separately installed stage packs. Place the
corresponding .mrstage files under MaineRacing/Stages in your home directory.
For scripted stage comparisons you can place the local RallyKit library under
VehicleLabExperiments/RallyKit. Its models and external stage data have
separate distribution terms. The optional Pond Unreal material pack provides
forest lighting, road materials and undergrowth. It is separate from source.
The basic simulator can run without those materials.

Use the following launch arguments to compare suspension on the same route
with the 670 HP car, Dirt tires and matched driver aids. Keep the standard
setup for the baseline. Add -RallyBalance for the passive damper trial.

    -GravelRide -RideFront=0.90 -RideRear=1.05
    -GravelRide -RideFront=0.90 -RideRear=1.05 -RideFD=0.85 -RideRD=0.80 -RallyBalance

Use a fresh output name for each case. For example, run a Mini Rally comparison
with python -B experiments/corner-lab/run.py tour loose mini. The full corner
report requires matching tour and pulse runs on all three routes. Morton
analysis scripts expect a local rally-stage recording and setup revision.
Their event windows are specific to the course. Evaluate lateral space and
recovery together before considering changes to defaults.

## Slide and load studies

    python -B -m unittest discover -s experiments/slide
    python -B experiments/slide/prepare.py

The second command makes an isolated source and content copy in
VehicleLabExperiments/local/slide-sim. Build that project's CarSimEditor
Win64 Development target with UE 5.8. The replay hooks stay out of releases.
Run experiments/slide/lab.py with --source pointing at your own compatible
driver CSV and keep the matching setup JSONL alongside it. The fixed study
requires a continuous approach through 268.9 to 276.4 seconds with the
maneuver at 272 to 274.5 seconds. Arbitrary sessions are not comparable.
Use load_run.py --lab with the resulting batch folder. The optional rebound
experiment uses sweep_build.py and sweep_build.py --late on the specified
Windows toolchain and sweep_run.py --control with the control case folder.
Preserve the original control and compare the same command digest.

## Local paths and checks

Set CARSIM_EXE to the packaged executable for Corner Lab, Surface Lab or the
Morton runners. UE_EDITOR selects the editor executable for Surface Lab and
the slide harness. For the slide build, use the matching Visual Studio x64
developer environment. The builder can also discover MSVC through vswhere.
The two Morton launchers use the replay and metrics code in the morton folder
and write to their own experiment directories.

From the repository root, run the synthetic checks with
`python -B experiments/morton-balance/test_metrics.py`,
`node experiments/surface-lab/test_report.mjs` and
`python -B -m unittest discover -s experiments/slide`.

## Validation context

Racing Research revision 60afa02, docs/chrono-vdrift-review.md and
benchmarks/bump.md distinguish nominal allocation from delivered torque
and report a repeatable 120 Hz reference. Keep the original bump window
and compare the same scenario, setup and units. The reference 1120 kg
Racing setup in configs/baseline_setup.json differs from the Dirt trials.
See configs/parameter_provenance.json for the assumptions. These tests can
detect simulation regressions. Real-world tuning needs matched measurements.

## Optional forest content authoring

Use a separate local authoring copy with the full Unreal content. The scripts
write materials and meshes under /Game/Pond. Keep editor assets and all source
images local. Binary import metadata can contain machine-specific paths.
Use the standard build without this pack to test basic course support.

1. Use the external stage importer for Shag Pond and Morton Cutoff. Put the
   packs in the home folder under MaineRacing/Stages. Run Mini Rally with
   -ForestSurvey and copy the generated Saved/forest.csv to
   VehicleLabExperiments/local/forest-lab/forest.csv in the home folder.
2. From experiments run node shag-pond/atlas.mjs, node shag-pond/cover.mjs
   and node forest-lab/cover.mjs. Add --loop to generate only the Mini Rally map
   without reading a Morton pack. Outputs go to VehicleLabExperiments/local.
3. Supply licensed gravel.jpg, gravel-normal.jpg, aggregate.jpg,
   aggregate-normal.jpg and duff.jpg in the local textures subfolder.
   The original inputs were Gravel Road, Gravel Stones and Leaves Forest
   Ground from Poly Haven. The optional detail_assets.py downloader uses
   the Poly Haven manifests for fern_02, pine_sapling_small and
   stony_dirt_path. See [asset license](https://polyhaven.com/license).
   Check usage and redistribution terms for external content independently.
4. Run Blender in background factory mode with auto-execution disabled
   and shag-pond/detail_meshes.py as the Python script. In UE 5.8 run
   shag-pond/materials.py, shag-pond/detail_materials.py and then
   forest-lab/materials.py using the PythonScript commandlet. Inspect the
   resulting materials. The project cooks /Game/Pond when installed. No
   external packs are included in Git.

## Windows consolidation check

UE 5.8, Win64 Shipping, local game assets. The build used -NoPCH
-DisableAdaptiveUnity -ForceUnity -NoUBA -MaxParallelActions=1
-UBADisableWaitOnMem on a memory-constrained workstation. These flags
are local build options. They do not change the default project settings.

The previous package and the integrated build both completed the scripted
930.798 m Mini Rally lap in 103.83209 s. Maximum path error was 0.96706 m
and 0.96336 m respectively. The drive check measured front load fractions
of 0.58052 and 0.58045. These are single matched runs, not evidence of
real-world accuracy. Recheck the baseline after changing assets or presets.
Use the full content check before comparing the enhanced forest build.
The original release inventory stays unchanged. The update inventory
records three replacement summer materials, three Mini Rally assets and
50 forest assets. A content match does not establish distribution rights.
