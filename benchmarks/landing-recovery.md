# Race suspension and landing recovery | Win64, 14 December 2026

The 670 HP car now absorbs more of a hard touchdown through the suspension before the chassis strikes the ground. On the straight 94 km/h jump, the forward landing still occurred nose down at 21.5°. Flight lasted 1.058 s in both builds. The original car then rotated 18.08° and drifted 16.03 m. The revised car stayed straight at the exported precision.

## Matched jump results

| 94 km/h target, 120 Hz | Forward before | Forward after | Reverse before | Reverse after |
|---|---:|---:|---:|---:|
| Approach speed, km/h | 94.41 | 94.41 | 94.52 | 94.52 |
| All tires in flight, s | 1.058 | 1.058 | 0.483 | 0.483 |
| Pitch at first touch, degrees | −22.19 | −21.50 | −20.02 | −19.74 |
| Longest rear axle loss of ground after touch, s | 0.425 | 0.158 | 0.342 | 0.292 |
| Suspension recovery, s | 2.367 | 1.425 | 1.550 | 1.242 |
| Final heading change, degrees | 18.08 | 0.00 | 3.65 | 0.00 |
| Largest chassis collision impulse, N·s | 1,210 | 0 | 2,755 | 0 |
| Peak 50 ms body vertical acceleration, g | 4.67 | 2.70 | 5.59 | 5.11 |
| Peak sum of tire loads, kN | 42.33 | 49.33 | 32.45 | 81.06 |
| Peak single tire load, kN | 11.33 | 22.51 | 11.94 | 36.34 |

The reverse approach uses the opposite face of an asymmetric ramp. The full suite takes the median of three runs per direction. The paired study adds chassis collision notifications and compares both force models in the same executable. Positive notification impulses after the coast marker are converted from kg·cm/s to N·s. These notifications omit wheel-ray forces. Reported loads sum the modeled tire reactions and exclude the separate chassis strike. A change in where the load travels explains how peak tire force can rise while body acceleration falls.

**The tire peaks need validation.** The reverse run puts about 36 kN through a single tire for a short interval. CarSim has direct wheel springs, no separately integrated unsprung mass, and no tire, mount or structural failure model. The measured acceleration is a velocity difference in the car frame. Neither the peaks nor the 50 ms means establish real vehicle or occupant loads.

## What changed

- The [old baseline](driving-suite.md) showed a rear impact after the front landed. With force-based suspension enabled, Chaos clamps spring travel at full bump. Continued road approach then contributes no new spring displacement to the damper. We measured independent chassis impulses at that point.
- The [new race-car force law](../unreal/CarSim/Source/CarSim/CarJounceStop.h) retains the original tender spring, main rates and rebound curve. Above 1.75 m/s compression velocity an additional 0.8 of the native damper coefficient acts only on the excess speed. This brings the nominal fast compression slope from 0.12 to 0.92. It also dissipates energy before the spring reaches its limit.
- The stop engages over the last 50 mm or one quarter of available travel, whichever is smaller. Its incremental stiffness rises linearly to four times the main spring rate. Continued compression past the travel limit represents residual tire and mount compliance. The model integrates engagement over displacement, differences that quantity for viscous resistance and clamps the resulting stop force at zero on release. It cannot pull on the road.
- [CarMovement](../unreal/CarSim/Source/CarSim/CarMovement.cpp) adds that reaction once, upstream of the anti-roll bar, tire grip and chassis force. All compliant race venues use the same model. It has no check for a jump, test lane, heading or yaw. There is no steering intervention, orientation correction, speed cap or additional airborne stabilization.
- A newly created suspension uses the actual initial compression for its first sample. Subsequent airborne samples record full extension, so the next touchdown still develops compression damping. At the gravel handbrake start, the stationary rear wheel at 6.713 cm compression now supports 2.02 kN, consistent with the 48 kN/m rear spring after subtracting 2.5 cm of tender travel. A discarded prototype produced 24.37 kN by differentiating that initial pose against zero.
- The earlier prototype also increased residual rotation in the Firm handbrake test to 19.98°/s. Initializing the history and reserving the extra compression branch for larger impacts reduced that to 15.48°/s. The original result was 15.68°/s. The [existing requirement](checkpoint-24af1c6.md) remains below 12°/s. Three matched final tests still missed that threshold.

## Sensitivity and acceptance

[Paired measurements and SHA-256 hashes](landing-win64.csv) cover 28 launches. Each direction has three solver rates at 94 km/h, two offsets of ±25 cm at 120 Hz and two additional 120 Hz targets of 88 and 100 km/h. Each condition runs with the original and revised suspension. The high-rate audit checks consecutive solver steps from one second before coasting through the end. The engine starts with its world clock before the experiment clock activates. The approach speed difference within each pair must stay under 0.1 km/h.

All 14 pairs had a smaller peak absolute 50 ms mean acceleration and earlier recovery. At 94 km/h and 120/240/480 Hz, forward recovery took 1.425/1.413/1.419 s and reverse recovery took 1.242/1.221/1.217 s. The largest forward 50 ms mean varied from 2.35 to 2.70 g across rates. Faster sampling still matters. At 100 km/h in reverse the revised car registered a 1,177 N·s chassis strike and 0.24° heading change. Bottoming remains possible.

The 25 cm offsets test different surface triangles on the flat central strip. A perfectly symmetric input can produce zero yaw. This result does not predict how the car will land with one side on a rut. Recovery uses the [original jump criteria](driving-suite.md) including a continuous 0.25 s within the contact, pitch-rate, load and acceleration bands. No relaxation of the sharp or smooth bump criteria was needed.

## Checks outside the jump

The final 144-process batch recorded 382,623 solver samples at 120 Hz with no reported drops. Each of the 48 conditions produced three byte-identical solver files. Direct comparison against the original 382,929-sample batch found 126 unchanged traces. The remaining 18 captures cover the jump and gravel. The capture duration can change because these runs terminate at a fixed position.

| Test | Captures | Result versus original |
|---|---:|---|
| 25 m skidpad | 72 | All trace hashes, lap digests and acceptance decisions matched. 51 accepted. The 64 km/h right-turn rejection and 65 km/h front saturation remain. |
| Slalom | 6 | Identical. Six gates and 33 ms median steering-to-yaw delay. |
| Trail braking | 12 | Identical. Minimum rear support 2.78 kN under braking. |
| Mid-corner lift | 12 | Identical. About 30°/s yaw rate at 200 ms. |
| Split braking | 12 | Identical. 26.79 m split, 20.08 m paved control. |
| Crest and landing | 6 | Earlier recovery in each direction. See jump table above. |
| Powered exit | 12 | Identical. 61.7% of positive hub torque delivered to the rear. |
| Repeated gravel | 12 | Different suspension history. Across all directions, controls and passes the largest changes were 0.0021 km/h mean speed, 0.00193 cm RMS path error, 0.00564 mm mean wear and 0.254 percentage points of tire samples without contact. |

The earlier 4,075 m front-left unloading is still present. Three additional full hill drives finished the 11,908 m course without recovery. In each 49-step window around that station the front-left tire carried zero load for seven solver samples, with a longest sequence of six samples (50 ms). The ray still found the surface in all seven samples. The original [hill study](cornering-summit-win64.csv) measured the same counts. A progressive compression stop cannot resolve an extension-side support question by itself.

The separate packaged physics benchmark passed 59 of 60 cases (batch `37620d31-ad91-4562-a372-d2a1b1bec6cd`). All 37 facility recordings matched the original SHA-256 references. Only the Firm gravel handbrake check failed. The additional brake-turn checks for the race and Lab cars, rear-wheel lock and snow handbrake tests passed. We kept the brake torque, tire friction curves, anti-roll bar and driver commands unchanged.

Windows source checks passed for venue assets, importers, browser handling, telemetry, the source launcher, the five MSVC C++17 programs and the five offline driving tests. The tire contact program covers the high-speed knee, static initialization, non-negative stop force and positive energy dissipation over a closed cycle at three rates. The driving tests check the recovery dwell at all three rates. No physical wheel test or macOS runtime was performed for this change.

## Reproduction

The tested executable is Win64 Shipping, Unreal 5.8.4-58902052, SHA-256 `1b185989c7ea554969fafe501aa4c286964a9a260e6b8db33eb7877bc4c0047d`. It uses the current C++ sources with the previously cooked Windows assets. Keep a separate copy of the original package and its trace directory. The following commands expect a new output directory for each capture. The two existing folders on the test machine are `builds/tests/drive-1214/full` and `builds/tests/drive-1214/final`.

```powershell
python -B scripts/test_driving_suite.py
python -B scripts/driving_suite.py --package builds/windows-landing --output builds/tests/replay-landing --workers 3 --verify-recovery
python -B scripts/landing_study.py builds/tests/replay-sensitivity --package builds/windows-landing --workers 2
python -B scripts/compare_driving.py builds/tests/drive-1214/full builds/tests/replay-landing
.\platforms\windows\Test-Drive.ps1 -PackageDir builds/windows-landing -Tests physics
```

Open `comparison.html` in the second capture directory. `comparison.csv` gives every maneuver metric and repeat range. Use `--analyze` with an existing capture to skip running Unreal. `--verify-win64` preserves the original check. The revised check overlays [updated metrics](recovery-win64.csv) and [updated hashes](recovery-traces-win64.csv) on those references. The test-only `-CarNoJounce` control restores the previous race force path including the old initialization. The Lab calibration stays separate.

## Evidence and limits

Racing Research was read-only at `60afa02`. Its [Chrono review](../../racing-research/docs/chrono-vdrift-review.md), pin `9faf13dd8f11`, motivated matching approach speed, preserving the 42–83 m Lab window and checking smaller integration steps. The [bump study](../../racing-research/benchmarks/bump.md), batch `b39b2980-d203-4c5c-bd03-6a41b7154f9b`, motivated keeping the continuous observation requirement. No matched Chrono run was available.

LibreCorsa at `9c0b43225c48`, [VehiclePhysics.ts](../../racing-research/references/librecorsa/src/lib/sim/f12026-car/VehiclePhysics.ts), treats compression and rebound separately and models a dissipative bump rubber. It represents unsprung mass and linkage leverage, with +Y up and +Z forward. CarSim uses direct wheel rates, +Z up, +X forward and positive compression in centimetres. We used those design lessons and derived our own force law. No code, coefficients or assets were transferred.

The [setup](../configs/baseline_setup.json) and [provenance](../configs/parameter_provenance.json) describe assumed values, including 1,120 kg, 58% static front weight, 0.50 m CG, 50 kN/m nominal springs and 0.45 damping ratio. Race rear spring rate is scaled by 0.96. The active engine is 922 Nm. The 300 Nm Lab parameter does not apply. No measured shock dyno curves or real jump data were available.

**Research follow-up.** Repeat the 94 and 100 km/h approaches on the same tabletop profile with independently modeled unsprung mass, tire vertical stiffness and measured compression-stop curves. Add a one-wheel height difference and a small entry yaw. Compare integrated contact impulses, 50 ms loads, yaw moment and recovery time at 120/240/480 Hz. This would test both peak load plausibility and sensitivity to asymmetric landings.
