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
For scripted stage comparisons place the local RallyKit library under
VehicleLabExperiments/RallyKit. Its models and external stage data have
separate distribution terms. The optional Pond Unreal material pack provides
forest lighting, road materials and undergrowth. It is separate from source.
The basic simulator can run without those materials.

Use the following launch arguments to compare suspension on the same route
with the 670 HP car, Dirt tires and matched driver aids. Keep the standard
setup for the baseline. Add -RallyBalance for the passive damper trial.

    -GravelRide -RideFront=0.90 -RideRear=1.05 -RideFD=0.85 -RideRD=0.80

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

## Validation context

Racing Research revision 60afa02, docs/chrono-vdrift-review.md and
benchmarks/bump.md distinguish nominal allocation from delivered torque
and report a repeatable 120 Hz reference. Keep the original bump window
and compare the same scenario, setup and units. The reference 1120 kg
Racing setup in configs/baseline_setup.json differs from the Dirt trials.
See configs/parameter_provenance.json for the assumptions. These tests can
detect simulation regressions. Real-world tuning needs matched measurements.
