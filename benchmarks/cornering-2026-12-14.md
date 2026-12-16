# 670 HP cornering and steering feedback | 14 December 2026

**Use 63 km/h on the 25 m circle as the next matched control.** All six runs passed there with about 1.25 g inward acceleration and 0.038 m maximum radius error. The first inconsistent target was 64 km/h. At 65 km/h the driver could still complete the lap, but the front tires ran out of grip and steering demand nearly doubled. Keep the suspension, tire and aero settings fixed while investigating the directional difference.

[Circle and pedal results](cornering-win64.csv) include all run IDs, measured-lap digests and gate outcomes. [Summit results](cornering-summit-win64.csv) cover six new full climbs. Raw telemetry, profiles and executables stay under ignored build folders.

## Speed sweep

Win64 Shipping, UE 5.8.4-58902052, Racing tires, Auto traction control, High ABS, Sport balance, automatic gears. The race profile was confirmed by the active setup event, 922 N·m peak torque and 0.55 nominal rear allocation. The 300 N·m entry in [baseline_setup.json](../configs/baseline_setup.json) is the Lab parameter. Mass 1120 kg, static front fraction 0.58, CG height setting 50 cm and 50 kN/m base wheel rates are [assumptions](../configs/parameter_provenance.json). Race handling adds 2.5 cm of droop, 0.96 rear rate scaling and the 1100 N/m front bar. Unreal uses cm, X forward, Y right and Z up. Results below use SI units, averaging left and right after converting inward acceleration, road-wheel angle and yaw to positive.

| Target km/h | Passed | Inward m/s² | Yaw °/s | Front angle ° | Front / rear grip used | Steering weight multiplier |
|---:|---:|---:|---:|---:|---:|---:|
| 30 | 6/6 | 2.79 | 19.16 | 6.26 | 23% / 21% | 1.00 |
| 40 | 6/6 | 4.97 | 25.54 | 6.30 | 40% / 36% | 1.00 |
| 50 | 6/6 | 7.76 | 31.92 | 6.18 | 61% / 56% | 1.00 |
| 55 | 6/6 | 9.37 | 35.05 | 6.22 | 73% / 67% | 1.00 |
| 60 | 6/6 | 11.13 | 38.22 | 6.40 | 87% / 79% | 0.93 |
| 62 | 6/6 | 11.87 | 39.45 | 6.68 | 93% / 85% | 0.80 |
| 63 | 6/6 | 12.26 | 40.10 | 6.84 | 96% / 87% | 0.71 |
| 64, left only | 6/6 | 12.66 | 40.76 | 7.00 | 99% / 90% | 0.63 |
| 64, right only | 0/6 | — | — | — | — | — |
| 65 | 6/6 | 12.83 | 40.74 | 12.82 | 100% / 94% | 0.35 |
| 66, 67, 70 | 0/18 | — | — | — | — | — |

On the verified pavement, the existing driver ramps speed over six seconds, warms up for one lap and measures a full lap at 120 Hz. Race tests end after measurement or the pedal pulse. The original Lab protocol still brakes to rest. Both use the course limits in [skidpad.json](../unreal/CarSim/Content/Data/skidpad.json). Each direction and target ran in three fresh processes. The six additional 64 km/h runs on the final build reproduced the original sample digests. Identical deterministic runs measure repeatability, not uncertainty in the assumed car.

- At 64, yaw rate and inward acceleration standard deviations were 0.360 °/s and 0.142 m/s² left versus 0.755 °/s and 0.311 m/s² right. Limits are 0.5 °/s and 0.25 m/s². Both directions stayed inside 0.081 m path error. The outside front clipped in 29.0% of left-turn solver steps and 65.7% of right-turn steps (runs `19832419` and `D0BF8600`). At 63, both were below 1%. The inside rear still had road-ray hits throughout both 64 km/h laps. The cause of the directional difference remains open.
- At 65, the driver spent about 28% of the measured lap at ≥99% steering command and 10.98 s at its radius correction bound over the drive. Both front tires clipped throughout the measured lap. At 66 the driver spent 76–80% of the lap near full steering and missed the radius by 1.82–1.90 m. At 67 and 70 the car crossed the 2 m departure limit in warmup. These results bound this driver, path, setup and speed ramp. They do not establish an absolute maximum corner speed.

## Sharing grip

Three matched entries per direction per pedal test. Samples for the 60 km/h entry lap matched byte for byte across conditions within each direction. After that lap steering **input** stays fixed for 0.60 s. The speed-dependent steering map and assists remain active. The window spans 0.10–0.50 s after the request. Each fraction sums wheel force magnitudes over the window and divides by the summed available grip of loaded tires on that axle. X and Y are absolute wheel-local components. Combined use sums the per-tire vector lengths. The components need not add to 100%.

| Request | Forward km/h | Longitudinal g | Inward g | Front X / Y / combined | Rear X / Y / combined |
|---|---:|---:|---:|---:|---:|
| Coast | 58.4 | −0.20 | 1.09 | 7% / 84% / 84% | 9% / 78% / 78% |
| Brake 60% down to zero | 55.1 | −0.46 | 1.01 | 30% / 81% / 87% | 22% / 77% / 81% |
| Throttle 85% | 64.4 | +0.34 | 1.30 | 26% / 96% / 100% | 34% / 92% / 99.7% |

Applying the brake and easing off shifted more front capacity toward slowing the car than coasting. Power left little reserve at either axle. Speeds and loads diverged after the pedal request. The brake case isolates a release while already turning.

The 25% physical wheel run also captured a left turn at roughly 506–542 m. As the driver released the brake and added steering, the front longitudinal share fell from 89% to 64% to 3% and the lateral share rose from 34% to 42% to 60% (solver steps 2000–2021, 2022–2041 and 2042–2061). On exit, mean front road-wheel angle decreased in magnitude from 1.26° to 0.72° as processed throttle rose from 56% to 82%. Front lateral share fell from 66% to 38% while rear longitudinal share rose from 20% to 34% (2062–2071 versus 2093–2113). These are observations from a single drive with changing speed, grade and line.

## What happened near 4075 m

Three checkpoint climbs reproduced the six-step zero-load interval. Three instrumented climbs repeated it at about 93.5 km/h on a left bend. In a ±24-step window around the nearest driver frame, FL read 0.00 N for six consecutive 120 Hz steps (50 ms) and one additional step. All seven road rays hit in each run. At logged precision all seven produced zero grip, forward force and side force. The Chaos wheel contact bit can toggle at tiny residual loads. Use the separate road ray flag to diagnose separation.

The compliant rebound model already brought support to zero before the bar on two steps. On the other five, the remaining support was at most 59 N. Differential front travel made the bar unload the inside tire up to that available support. With only the bar switched off, three full reruns had minimum FL loads of 8.27, 8.52 and 9.19 N. The slightly changed trajectory matters. The within-step support channels provide stronger evidence for the mechanism than the alternate drives alone.

The suspension can push only while support is positive. That explains the simulation result without requiring a wheel in the air. There is no measured car or road profile to establish real-world accuracy. Adding an artificial minimum load would create grip in this window. No production rates or force limits were changed.

## G920 checks

The feedback model uses combined front utilization and slip for steering lightening, signed rear motion and excess slip for the directional cue, Mini Rally groove depth plus wear for rut crossings, and suspension compression speed for bumps. The normalized cue gains are initial estimates. A virtual 50% strength test at the same steering angle gave 0.183 with reserve, 0.117 at front saturation and 0.045 in a wide slide. The rear cue rose from 0.010 to 0.080 and reversed with the slide. A 20 mm single-step groove crossing gave 0.054 at 30, 60 and 120 Hz after correcting the initial rate dependency.

The final packaged wheel test passed simulated calibration, reversal, disconnection, road mute, bounds, rest and a paved-to-gravel shoulder crossing. The shoulder peak was 0.390 versus 0.195 on pavement in this scripted maneuver. Both braking profiles passed the telemetry audit with 6096 solver rows and 1512 linked frames each. The four 120 Hz Lab controls matched [win64-v3.csv](win64-v3.csv) by sample SHA-256.

### Physical hill passes

The first two driver-operated runs used a connected Logitech G920, 175% weight, 100% road and the existing inverted motor setting. The 5% run felt imperceptible to the driver. At 25% the driver felt the bumps but very little steering resistance. From 10 to 850 m, absolute wheel commands as a percentage of the full DirectInput range were as follows.

| Strength | Median | 95th percentile | Peak | Near 768 m | Front weight multiplier near 768 m |
|---:|---:|---:|---:|---:|---:|
| 5% | 0.80% | 1.85% | 3.69% | 1.59% | 0.622 |
| 25% | 3.80% | 11.12% | 22.75% | 7.51% | 0.578 |
| 60%, road 40% | 9.97% | 23.63% | 40.99% | 19.62% | 0.521 |

All three passes reached 100% modeled front grip use near 768 m. Speed and turn differed between passes. In the first two, mean absolute road cue before the strength cap was 0.020–0.023 with two front tires on pavement versus 0.203–0.212 with at least one on gravel. Surface, suspension motion and line varied together. The 6203 and 6414 recorded wheel requests, including zero commands, stayed within their caps and returned success. There were no dropped solver samples. A 400 ms frame gap on the first run occurred at the start line. None of these passes had a large sustained rear slide or a Mini Rally rut crossing. A successful DirectInput request cannot establish rim torque.

At 60% strength with 40% road and the same weight, the driver still found steering weak and the bumps less noticeable. Across the same distance window the estimated median absolute steering component rose from 3.39% to 9.93%. Peak road contribution fell from 16.25% to 15.60%. These estimates subtract the signed, strength-scaled road signal from the combined request where the output is below its cap. The third pass logged 8650 successful requests and no dropped solver samples. The lines and speeds differed, so matching peaks alone is insufficient to match perceived roughness.

Use `python -B scripts/cornering.py path/to/drive.csv --wheel-revision 3` to check a physical run. Use the actual setup revision in the driving CSV. The check expects a Pro recording covering the hill from the start through 850 m at a single strength. Use **Custom** in the telemetry viewer to plot the recorded feedback channels.

## Replay and provenance

Run from the checkout with the matching Windows package and Python 3.9 or newer.

```powershell
.\platforms\windows\Test-Cornering.ps1 -PackageDir builds\windows-g920 -Summit
.\platforms\windows\Test-Drive.ps1 -PackageDir builds\windows-g920 -ProTelemetry -Tests wheel_input,brake_turn,rally_ground
```

The first command includes every target above. The original study used 11 speeds, 18 pedal cases and six climbs. The follow-up added 63 and repeated 64. Each output directory contains the executable hash and per-case reports. Recalculate the summaries with `python -B scripts/cornering.py <directory>`. The archived CSV groups identical results and retains every run ID. A rejection is evidence only when the surface, setup, timing, samples and failure reason have been checked.

- Study executable SHA-256 `2ad37635f2a54610299402ad06d55654c927015d0c0d4cbb2cc5c0c6d9c16261`. Final G920 executable `2ed8394aba933c81aeda6d489cf6b4003e466e171fd983d0f1d818952e3c0db0`. The change between them concerned the rut pulse and its test. The isolated builds use the checkpoint sources and assets plus this work, excluding concurrent snow-handbrake edits.
- Racing Research `docs/chrono-vdrift-review.md` §4 at checkout `60afa02` guided the matched circular runs. The working lock pins Chrono `9faf13dd8f11` and VDrift `b4338c00ae84`. Its `benchmarks/bump.md`, `specifications/bump.md` and `experiments/bump.md` informed the separation of load, contact and sample timing. No external simulator was run.
- LibreCorsa `9c0b43225c48`, `src/lib/sim/ac-tyre.ts`, `src/lib/input/ffb-shaper.ts` and `scripts/verify/verify-ffb-cues.ts` informed the separate axle cues and tests. CarSim uses its own solved force-to-limit ratios and slip in degrees. LibreCorsa's normalized slip values are not interchangeable. Source inspection only, following `licensing/librecorsa.md`. No external code, assets or coefficients were imported.
- **Research follow-up** — run mirrored 25 m circles at 63, 64 and 65 km/h with the same ramp and assists, first with path control and then with mirrored recorded steering. Record corner loads, wheel slips, requested and delivered steering, force saturation, yaw and body sideslip at 120 Hz or better. Vary starting azimuth to separate surface or coordinate effects from controller behavior. For the climb, replay the four road heights and velocities through 4070–4080 m with the bar at 0 and 1100 N/m, recording spring support, damping, bar transfer and ray separation separately.
