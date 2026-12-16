# CarSim physics benchmarks

The 14 December 2026 baseline captures **Win64 Shipping on Unreal 5.8.4-58902052**. The [reference table](win64-v3.csv) holds results from the original experiments, including run IDs, course digests and SHA-256 hashes of the exported samples. Each row represents one condition. Empty fields are inapplicable. The [checkpoint verification](checkpoint-24af1c6.md) records a separate replay of the packaged game and the outstanding gravel braking failure.

## Replay the Windows package

The [670 HP cornering study](cornering-2026-12-14.md) adds a speed sweep in both directions, matched pedal changes, front bar comparisons and wheel feedback checks.

The [automated driving suite](driving-suite.md) extends that sweep to eight maneuvers with mirrored controls, three repeats per condition and a 120 Hz trace audit. Its report includes the jump recovery plots and the all-paved and wear-off comparisons.

The [landing recovery study](landing-recovery.md) compares the race suspension before and after adding a progressive stop and high-speed compression damping. It preserves the original driving reference and checks the revised model separately.

Run from the repository root in PowerShell 7 with a [packaged build](../platforms/windows/README.md#launch-or-package). These commands use temporary profiles. They do not need the research checkout or optional stage packs.

```powershell
.\platforms\windows\Test-Drive.ps1 -Packaged -Tests physics
.\platforms\windows\Test-Drive.ps1 -Packaged -Tests grip_loose,grip_brake,grip_front,grip_rear,hill_gravel_audio,hill_sound
```

To test a separate build, replace `-Packaged` with `-PackageDir "path to the directory containing CarSim.exe"`. The runner prints a new directory under `builds/tests/`. Use the JSON reports to identify a failed assertion even if the process returned zero. The audio checks use a 120 Hz game clock and an offline mixer in their own profiles. Inspect the WAV files under each test's `Saved/Tests/` directory.

The [physics suite](../platforms/windows/PhysicsBenchmarks.ps1) runs the original 39 cases, eight additional checks, two extra launches per lane and rate, and one legacy control. Of these 60 launches, 37 produce facility recordings checked against the table. The remaining cases use the simulator's assertions, including the expected rejection of an unsupported suspension setup. The suite also checks for three complete hill climbs without recovery and 29,775 successful road probes.

Compare `physics/observed.csv` with the reference table. The runner checks the course, model, clock, sample count and exact sample file hash. A mismatch is a prompt to inspect the signals. Compiler, engine or export format changes can alter a digest. Keep the prior table when adopting a new baseline and record the reason for each change. Keep binaries, WAVs, personal settings and raw telemetry out of Git.

## Measurement conditions

The active profile is **facility** on the Dynamics Pad, even when the garage lists 670 HP. The [setup](../configs/baseline_setup.json) specifies Racing tires and Sport balance. The experiments use High ABS and Auto traction control. Mass of 1,120 kg, 58% front weight, 50 kN/m wheel rates and dimensionless damping ratios of 0.45 are [assumptions](../configs/parameter_provenance.json). The hill car uses its own suspension.

Both lanes use 25, 50 and 75 mm obstacles at 30 km/h. The [rectangles](../unreal/CarSim/Content/Data/bump_lane.json) are 0.60 m long. The [raised cosines](../unreal/CarSim/Content/Data/smooth_bump_lane.json) are 2 m long. Retain actor X = 42–83 m, braking at 85 m and the 10 Hz filter on world-Z center-of-mass acceleration. Unreal uses X forward, Y right and Z up. Heave is measured from rest. Each step study changes the controller and sample rate along with the solver.

| 120 Hz case | Samples | Peak, m/s² | RMS, m/s² | Heave, cm | Pitch, ° |
|---|---:|---:|---:|---:|---:|
| Original point contact, sharp | 586 | 31.504 | 3.851 | 5.09 | 2.40 |
| Rolling contact and v3 damper, sharp | 587 | 12.493 | 1.793 | 3.62 | 1.38 |
| Rolling contact and v3 damper, smooth | 587 | 7.608 | 2.051 | 4.11 | 1.71 |

The original control matches Racing Research batch `b39b2980-d203-4c5c-bd03-6a41b7154f9b` in `benchmarks/bump.md`. The measurement contract in `specifications/bump.md` requires 0.25 s continuously within ±0.5 m/s². **Official settling remains unavailable** in the original window. The longer auxiliary trace is reported separately. The research review at `60afa02` with local changes used Chrono `9faf13dd8f11` and VDrift `b4338c00ae84` for source comparisons. The runtime results here come from CarSim. There was no instrumented vehicle validation.

## Archived comparisons

These are the contemporaneous reports from the working tree based on `c3b7b8c`. Their local analysis commands describe the original experiment directories. The commands above reproduce the current checks from a checkout.

1. [Initial review and mountain observations](physics-review-2026-12-14.md)
2. [Point versus rolling contact and rebound limits](suspension-contact-comparison-2026-12-14.md)
3. [Smooth and sharp obstacles with the first relief curve](smooth-bump-followup-2026-12-14.md)
4. [Front unloading on the 50 mm obstacle](front-unloading-2026-12-14.md)
5. [Body motion, wheel support and v3 tradeoffs](body-motion-2026-12-14.md)
6. [Pavement braking and tire sound](pavement-tire-audio-2026-12-14.md)
7. [Gravel, soil and snow sound](loose-tire-audio-2026-12-14.md)

Related tests cover [loose braking](../docs/loose-braking.md), [Mini Rally road wear](../docs/mini-rally-road.md) and [telemetry integrity](../docs/telemetry.md).
