# CarSim physics review | 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

**Start with how a wheel loses and regains support.** The Dynamics Pad can pull the chassis down as a wheel runs off a bump. The hill car already limits that force, yet a wheel can register road contact while carrying zero load. Both observations matter when tuning the car for a rough road. Keep the current spring and grip settings as controls.

## 1. Separate road contact, wheel load and chassis force

I reproduced the Racing Research benchmark (`../racing-research/benchmarks/bump.md`) byte for byte in a fresh Windows launch, run `DCB2CFDB`. The 586 samples match all three original runs, `E5E7AF26`, `6277B371` and `4461E2D6`. In all of them the setup says **670 HP** but the telemetry profile is **facility**. [CarLab.h](../unreal/CarSim/Source/CarSim/CarLab.h) selects the race model by both vehicle and venue.

The facility baseline uses Racing tires, Sport dirt balance, 50,000 N/m wheel rates, a dimensionless damping ratio of 0.45, 8 cm bump and 12 cm droop. Its static front support fraction was 0.58055. The hill runs logged `midnight26`, a 0.96 rear spring multiplier, 2.5 cm extra droop, nonlinear damping, a front bar and a 922 N·m engine scale. They used the default setup, without applying the named Rough Pavement preset. Compare changes within each profile.

### What the physics rate changes

I held each course, setup, target speed and x = 42–83 m window fixed and varied the synchronous game and solver rate. Each case passed its timing, crossing, static support and speed checks. Peaks use the native sample rate and the same 10 Hz filter. Contact loss is the cumulative time without a ray hit per wheel. Left and right matched.

| Course | Hz | Filtered peak, m/s² | Most negative raw acceleration, m/s² | Front / rear loss, ms | Run |
|---|---:|---:|---:|---:|---|
| Sharp | 120 | 31.504 | −59.54 | 125 / 208 | `527B8509` |
| Sharp | 240 | 28.290 | −116.75 | 0 / 208 | `BDBE206F` |
| Sharp | 480 | 29.316 | −224.11 | 0 / 206 | `04C82607` |
| Smooth | 120 | 9.721 | −10.44 | 0 / 0 | `92BA5B5F` |
| Smooth | 240 | 9.378 | −10.03 | 0 / 0 | `3D0D56A5` |
| Smooth | 480 | 9.194 | −9.85 | 0 / 0 | `23FEF5B6` |

Both lanes use 25, 50 and 75 mm obstacles at 30 km/h. The rectangles are 0.60 m long and the raised cosines are 2 m long. Their difference includes both length and shape. The rate sweep also changes controller sampling and the instant each tire meets an edge. These are numerical sensitivity tests, one launch per setting.

**The negative force matters.** At the last sharp bump, each front spring reported about −29.45 kN while the displayed front tire load was 0 N. On this level lane, I estimated vertical acceleration as the sum of signed spring forces on contacting wheels divided by 1,120 kg, minus gravity. At 120 Hz the RMS error was 8.495 m/s² with same-row values and 0.0027 m/s² with the next row's forces. Using the next row's nonnegative tire loads gave 3.546 m/s². The same one-sample offset best fit all six runs. This points to downward chassis force and different output timing. Instrument the solver to locate the offset before shifting any telemetry channel globally.

[ReadCorner](../unreal/CarSim/Source/CarSim/CarLab.cpp) clips the reported load at zero. [The compliant race path](../unreal/CarSim/Source/CarSim/CarMovement.cpp) limits extension force before the native suspension calculation. In separate hill-car bump tests at 30 Hz logging, no contacting spring fell below −0.1 N with compliance active. With `-HillBaseRide`, the minimum was −17.80 kN on sharp bumps and −2.16 kN on smooth ones. That switch changes several suspension features together. The hill runs use a different controller and can miss substep peaks.

**First prototype** — On an opt-in facility profile, limit net support at the wheel before applying it to the body. Initialize the damper consistently on recontact. Log the ray hit, signed spring and damper contributions, applied support, tire load and solver tick together. Keep the original profile available. Proposed gates are no support below −0.1 N, zero load with no contact, unchanged static support within 1%, and under 5% change in filtered peak between 240 and 480 Hz. Also check the time integral of force and the duration of unloaded contact per corner. Run three repeats per case.

### Settling can be measured on the existing lane

The proposed rule (`../racing-research/specifications/bump.md`) requires 0.25 s continuously within ±0.5 m/s². The official trace gives only 0.167 s and its result remains unavailable. Three `-CarTest=bump -HillRideTrace` launches (`6F32BC60`, `82C424E1`, `2F4E90B3`) retained the identical official sample file and yielded 29 additional 120 Hz observations before the full stop command at x = 85 m.

I continued the 10 Hz filter from the first recorded filtered sample using successive vertical center-of-mass velocities. Maximum disagreement over the common window was 0.000394 m/s². The last nominal front-axle crossing occurred at actor x = 73.3565 m. The stable interval began at x = 81.5343 m and lasted 0.408 s to the last pre-stop sample. **Derived settling time was 0.975 s in all three runs.** The speed controller still made small brake corrections. This is an auxiliary measurement under speed control.

Keep `bump_lane_v1` and its course digest intact. Export a separate settling metric through x = 84.5 m, which gave 0.350 s in band here. Require three unchanged original-window checksums on the same build, sufficient dwell and no later excursion before the stop command. The car stopped near x = 90.48 m, within the 97 m limit. No braking-zone change is needed for this baseline.

## 2. Test the mountain and changes of surface

**Use two corners as repeatable load-transfer tests.** Three automated hill runs (`builds/tests/physics-review-1525620/summit_trace.json`) covered 11,908 m in 339.19 s each without recovery. All four rays still hit the road at the following observations. The force values are reported support estimates sampled at 30 Hz. They cannot establish physical wheel lift or a terrain defect.

| Station | Input and speed | Observation in three runs |
|---|---|---|
| 4,074.7 m | Left turn, full throttle, 93.6 km/h | Front left 0 N every time |
| 6,295.2 m | Left turn, 31.4% brake, 57.0 km/h | Rear left 56–62 N |

Repeat each approach with the recorded line and controls. Compare the actual surface to a locally planar test surface preserving the mean grade and cross slope. At solver rate record wheel-path height, surface normal, contact, load, slip, yaw and drive torque. Change one factor at a time. Only alter terrain if the effect follows the surface and exceeds the variation from repeated runs and a halved timestep. Unloading an inside tire in a turn can be legitimate.

**Preserve the existing road mesh for now.** The hill geometry check (`builds/tests/physics-review-1525620/hill_climb.json`) passed 29,775 probes on five paths. The largest grade change was 1.615 percentage points at 9,854 m, 2.65 m left of center. The 95th percentile was 0.327 points. Keep the existing limits of 2.1 and 0.40 points and zero missed probes. On the smooth test lane, changing collision segments from 32 to 128 at 120 Hz moved the peak from 9.702 to 9.727 m/s². Four entry phases spanned 9.721–9.764 m/s². This supports testing contact before adding detail to that lane.

**Make shoulder transitions consistent.** [SampleTread](../unreal/CarSim/Source/CarSim/CarMovement.cpp) samples three strips across a race tire for grip and normal. The center hit still sets suspension travel and tire response. The shoulder test (`builds/tests/physics-review-1525620/hill_shoulders.json`) found the expected material friction progression of 0.70, 0.58, 0.46 and 0.34 in both directions. Test weighting the lateral response across the same valid strips for Street and Dirt tires. Keep the center contact requirement and edge rejection. Run mirrored one-side crossings at 30 and 60 km/h with fixed steering, then braking. Check that pure-surface values stay unchanged, partial values stay between endpoints, and yaw reverses with comparable magnitude when mirrored.

Keep the existing surface ordering as a regression control. Racing tires (`builds/tests/physics-review-1525620/tire_types.json`) took 3.82 m on pavement and 5.98 m on gravel to slow from 10 to 2 m/s. Dirt tires took 4.84 and 4.39 m. The courses also use different settings, so isolate material effects on the same flat strip. In the season test (`builds/tests/physics-review-1525620/seasons.json`), equal braking pulses left 11.61 m/s on dry soil, 12.51 on snow and 13.87 on ice. A separate wet test (`builds/tests/physics-review-1525620/pad_features.json`) left 11.63 dry and 12.52 wet. Add one-wheel patch entries before tuning wet grip or adding ruts.

## 3. Check cornering and AWD before retuning

**Unreal.** Each direction of the 25 m skidpad produced three identical CSVs within that direction. Left/right mean inward acceleration was 2.8018/2.8021 m/s², yaw rate 19.188/19.190°/s and front roadwheel angle 6.2849/6.2849°. This checks symmetry near 30 km/h. To measure the onset of understeer, increase speed in 5 km/h increments with fixed assists, then repeat with light braking. Compare steering demand, actual radius, yaw and slip at matched speeds. Preserve the low-speed result within 1% and reject runs outside the tracking limits. Measure corner weights, center-of-gravity height and damper curves on one known vehicle before fitting parameters.

**Browser.** [Run.step](../browser/public/drive.mjs) uses one traction calculation for the whole car. Its minimum longitudinal reserve and brake boost allow combined demand above the model's scalar grip. In a one-step Hard-mode test on a flat straight at 500 m elevation and 27 m/s, full steering and braking gave 16.00 m/s² lateral and 8.77 m/s² tire braking against a 16.54 m/s² reference, about 10% over a circular limit. The calculation excludes drag and rolling losses. Test an explicit combined-force limit in Hard mode with 0%, 50% and 100% brakes on pavement and both shoulders. Check the normalized resultant stays within the chosen circle or ellipse and replay all difficulty modes. The browser does not resolve individual axle torque.

**AWD.** [CarLab.cpp](../unreal/CarSim/Source/CarSim/CarLab.cpp) and the installed UE 5.8 `TransmissionUtility.cpp` use rear share. Setup logs confirmed 55% nominal rear for the hill and 65% for Sport rally. Loose specifies 72% in source. VDrift `b4338c00ae84` assigns the setting to the front pair in the initial impulse (`../racing-research/references/vdrift/src/physics/driveline.h#L246`), opposite the guide (`../racing-research/references/vdrift/docs/Car_parameters.md#L116`). Clutches can redistribute torque. Keep nominal settings separate from wheel torque after locking, traction control and braking. No inversion of CarSim settings is justified.

## Focused requests for Racing Research

- **Chrono 10.0.0, `9faf13dd8f11`.** Compare point and envelope contact on one supported tire, holding static loads, wheel geometry, gravity, 30 km/h entry, rectangular obstacle edges and controller fixed. Use 120 and 240 Hz integration or finer matched steps, align on the nominal front axle and compare at 120 Hz with identical filtering and history. Return peak, impulse, contact duration, travel and timing for each obstacle. Report unsprung masses, damping units and unmatched inputs. Prototype longitudinal tire contact in CarSim only if the effect is consistent and larger than timestep sensitivity.
- **VDrift, `b4338c00ae84`.** Use the actual AWD solver with positive drive, equal wheel speeds and radii, fixed gear, no braking and minimal locking. Run nominal 35/65 and 65/35 front/rear plus 50/50 and allowed endpoints. Log parsed settings and axle impulse sums before and after clutches. Reject zero totals. Require initial shares within 0.1 percentage point of the proposed mapping before translating presets.

## Evidence and reproduction

The review (`../racing-research/docs/chrono-vdrift-review.md`), pins (`../racing-research/references.lock.json`) and bump protocol (`../racing-research/experiments/bump.md`) were read from Racing Research at `60afa02` with local changes. Its inventory matched both pins. Chrono was sparse and VDrift was inspected as source. Neither reference produced a runtime result here. No external code or assets were transferred.

CarSim checkout `c3b7b8c` had local venue changes. The UE 5.8.4-58902052 Shipping executable and lane SHA-256 hashes matched research batch `b39b2980-d203-4c5c-bd03-6a41b7154f9b`. The package's exact source revision remains unverified. [Baseline](../configs/baseline_setup.json) and [provenance](../configs/parameter_provenance.json) describe assumptions, including 1,120 kg and 58% front weight. Unreal uses centimeters, X forward, Y right, Z up. The test uses horizontal speed, actor X in meters and world vertical acceleration at the center of mass. Wheel travel is in centimeters. These results establish simulator behavior only.

**Runtime** — 39 packaged checks passed in an isolated copy with loose Content/Data. They covered the bump, step, spatial, phase, skidpad, race ride, hill, shoulder, season, pad, tire and rally tests. Local run reports (`builds/tests/physics-review-1525620/`), package hashes (`builds/tests/physics-review-1525620/hashes.csv`) and analysis (`builds/tests/physics-review-1525620/verify.py`) are excluded from Git. Recheck them from the CarSim root with `python -B builds/tests/physics-review-1525620/verify.py`.

To repeat with a fresh isolated package, follow the runner's copy procedure (`../racing-research/experiments/run.ps1`) in a new local test directory. Give each launch a unique user directory and report file. Use TestPad, headless and unattended. For bump and skidpad use the research launch flags. For hill and surface tests use `-Deterministic`. The important variations are below.

| Test selector | Additional flags |
|---|---|
| `-CarTest=bump` | `-HillRideTrace` for each extended observation |
| `-CarTest=step_bump` or `step_smooth` | `-CarStudyHz=120`, then 240 and 480 |
| `-CarTest=spatial_smooth` | `-CarStudyHz=120 -CarSpatialSegments=32`, then 64 and 128 |
| `-CarTest=phase_smooth` | `-CarStudyHz=120 -CarSpatialSegments=64 -CarPhaseQuarter=0`, then 1, 2 and 3 |
| `-CarTest=skidpad_left` or `skidpad_right` | Three fresh launches each |
| `-CarTest=hill_ride_sharp` or `hill_ride_smooth` | `-HillRideTrace` with and without `-HillBaseRide` |
| `-CarTest=hill_ride` | `-HillRideTrace` for three full ascents |

**Source checks** — MSVC C++17 differential and tire-response tests, shared assets, venue builder, RallyKit, stage importer and venue schema passed. The tire-response unit test covers effect triggers. The browser driving suite also passed under Node. No fresh Unreal build, source-only launcher test, external solver run or instrumented real-car comparison was performed.
