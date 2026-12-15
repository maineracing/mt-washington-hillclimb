# Suspension and tire contact comparison · 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

**At 30 km/h the new Unreal model reduced the sharp-lane peak by 38.3% and RMS by 30.6%.** The suspension stopped applying large downward forces when the wheel unloaded. Body heave increased and the tires briefly lost contact over the tallest smooth bump. All 39 original tests passed on both builds. Paired results (`builds/tests/contact-710121/before-after.csv`) · Repeat verification (`builds/tests/contact-710121/repeats.csv`) · [Earlier review](physics-review-2026-12-14.md)

## What changed

[CarMovement](../unreal/CarSim/Source/CarSim/CarMovement.cpp) bounds rebound before Chaos applies the suspension force and initializes recontact at full extension. The hill car retains its existing nonlinear suspension and front anti-roll bar. [TireContact](../unreal/CarSim/Source/CarSim/TireContact.h) samples a circular profile along the steered wheel to determine suspension travel. It uses four additional rays on a plane, with up to 24 on uneven surfaces. Both the center hit and its surface location are retained. The race car's three valid tread strips now determine lateral response as well as grip. No changes to terrain, presets, tire coefficients, the browser model or test windows.

The Racing Research review (`../racing-research/docs/chrono-vdrift-review.md`) at `60afa02` with local changes and the Chrono 10.0.0 pin (`../racing-research/references.lock.json`) at `9faf13dd8f11` motivated separate point and rolling tests and the timestep sweep. This was source evidence. All results below come from CarSim. No third-party code or assets were imported. The bump benchmark (`../racing-research/benchmarks/bump.md`) batch `b39b2980-d203-4c5c-bd03-6a41b7154f9b` and our rebuilt baseline had identical 586-row sharp-lane CSVs.

## Matched runs

Unreal 5.8.4-58902052 Win64 Shipping, CarSim `c3b7b8c` with the existing venue work. I built the baseline before integrating the physics changes and compared two isolated packages with identical cooked assets and loose data. Only the executable differed across 38 files. Before hashes (`builds/tests/contact-710121/before-files.csv`) · After hashes (`builds/tests/contact-710121/after-files.csv`)

The [facility setup](../configs/baseline_setup.json) uses Racing tires, Sport dirt balance, 1,120 kg, 58% nominal front weight, 50,000 N/m wheel rates, damping ratio 0.45 and 8/12 cm bump/droop. These are [assumptions](../configs/parameter_provenance.json). Unreal uses centimeters and X forward, Y right, Z up. The lane uses actor X from 42 to 83 m, 25/50/75 mm obstacles and horizontal speed control. Rectangles are 0.60 m long and raised cosines are 2 m long. Peaks below are absolute world-Z center-of-mass acceleration in m/s² with the same 10 Hz filter. Each baseline and rolling rate case produced identical sample hashes in three fresh runs. Rebound-only cases ran once.

| Lane | Hz | Original | Rebound only | Rolling + rebound | Before / after run prefixes |
|---|---:|---:|---:|---:|---|
| Sharp | 120 | 31.504 | 28.306 | 19.432 | 1E60B532 / DB43F682 |
| Sharp | 240 | 28.290 | 29.611 | 18.197 | C23E5CBA / 23DF40F3 |
| Sharp | 480 | 29.316 | 30.495 | 17.786 | 68F89DB5 / 2185A920 |
| Smooth | 120 | 9.721 | 7.979 | 8.012 | EDA03C89 / C0806878 |
| Smooth | 240 | 9.378 | 7.629 | 7.680 | FD450CDD / CDB3BB81 |
| Smooth | 480 | 9.194 | 7.463 | 7.513 | 7A46323D / 71B60BC9 |

The rolling profile accounts for most of the reduction on sharp steps. On the smooth lane the rebound limit accounts for the reduction. With rolling contact, doubling the rate from 240 to 480 Hz changed peaks by −2.26% and −2.16%, within the 5% gate. The 120 Hz sharp result remains 9.25% above 480 Hz. The rate sweep also changes controller sampling and obstacle entry phase.

### Standard sharp run at 120 Hz

Before 350E8FDC (`builds/tests/contact-710121/before/bump.json`) and after CD9FBAE0 (`builds/tests/contact-710121/after/bump.json`) use the same course digest. The updated car spent one extra sample in the window, with 587 samples. Maximum speed error fell from 0.292 to 0.241 km/h.

| Measurement | Before | After |
|---|---:|---:|
| Filtered RMS, m/s² | 3.851 | 2.671 |
| Most negative raw acceleration, m/s² | −59.54 | −6.96 |
| Minimum signed support on contact, N | −29,447.85 | −0.0006 |
| Peak corner support, kN | 37.42 | 22.00 |
| Peak body heave, cm | 5.09 | 5.30 |
| Front left / rear left travel range, cm | 13.86 / 12.33 | 12.72 / 10.47 |
| Front left / rear left ray misses, ms | 125 / 208 | 117 / 175 |
| Front left / rear left with hit but load below 1 N, ms | 25 / 25 | 42 / 8 |
| Signed support impulse FL / FR / RL / RR, N·s | 15528 / 15528 / 11287 / 11287 | 15556 / 15556 / 11306 / 11306 |

Across the analyzed bump traces, minimum updated support was −0.0041 N, within the −0.1 N rounding tolerance. Every missed ray in the facility CSVs had zero reported load. At 120 Hz, predicting acceleration from the following row's tire loads divided by mass minus gravity reduced sharp-lane RMS disagreement from 3.54 to 0.00194 m/s². The one-sample offset remains. We did not shift channels or measure the spring and damper separately inside Chaos.

**Tradeoff on smooth ground.** The tallest smooth bump now produces 50/75 ms of front/rear ray misses at 120 Hz and 42/65 ms at 480 Hz. Rebound-only runs also show these losses. Smooth-lane peak heave increased from 4.44 to 4.84 cm at 120 Hz. This model has no separate vertical wheel mass or deformable tire. Ray misses alone cannot establish actual vehicle wheel lift.

**Settling.** The original window (`../racing-research/specifications/bump.md`) still provides only 0.167/0.183 s in the ±0.5 m/s² band, short of the required 0.25 s. Extending the same filter offline up to the stop command at 85 m gave 0.975/0.967 s to settle in all three runs. The difference is one sample. This auxiliary result uses the nominal front axle 1.36 m ahead of the actor. The official metric stays unavailable.

## Handling and coverage

- Worst static corner change was 0.00053%. The largest change in skidpad inward acceleration, yaw rate, steering or roll was 0.0068%. Both met the 1% gates. Three runs per direction repeated byte for byte within each build.
- The 11.908 km automated hill runs finished in 339.186–339.190 s before and about 339.185 s after. All six had zero recoveries and no logged contact misses. The front left still unloaded near station 4,075 m. The hill profile uses its own controller and 30 Hz telemetry. The road test passed all 29,775 probes on both builds.
- Shoulder friction progressed through 0.70, 0.58, 0.46 and 0.34 on both sides. The expanded shoulder check verified Street and Dirt response at each fraction. All six tire braking distances changed by less than 2 mm. Mirrored dynamic shoulder crossings remain untested.
- All 39 paired cases passed, including the rate, entry phase, mesh density, skidpad, hill ride, shoulder, tire, season, pad and rally tests. Eight additional cases passed per build, including the expected unsupported-setup rejection, both geometry checks, smooth bump, spring and skid comparisons, workflow and dirt pad. Nine legacy-mode sample files matched the pre-change build byte for byte.
- Both Windows Shipping builds and the updated Editor module built successfully. Editor warnings were confined to existing HUD float conversions. MSVC C++17 differential, tire response and [contact tests](../scripts/test_tire_contact.cpp), Node browser tests, shared assets, venue builder, RallyKit, stage importer, venue validation and the source-only launcher check passed. No macOS, graphical driving or frame-time testing was performed.

## Repeat or investigate

Use the runner (`builds/tests/contact-710121/run.ps1`) with a fresh output name and `-PackageName before` or `-PackageName after`. The updated executable supports test-only `-CarLegacyContact` and `-CarPointContact` controls. The analysis (`builds/tests/contact-710121/analyze.py`) and verification (`builds/tests/contact-710121/validate.py`) use local ignored traces. Run these commands from the CarSim root.

```powershell
python -B builds/tests/contact-710121/analyze.py before after
python -B builds/tests/contact-710121/validate.py
```

**Racing Research follow-up.** Compare point and envelope contact in pinned Chrono on the 75 mm × 2 m raised cosine at 30 km/h. Match the 0.325 m radius, static corner loads, damping convention and 120/240/480 Hz rates where possible. Record wheel-center height, normal force, sprung acceleration, loss and recontact times, and the unsprung mass and tire stiffness used. Match the filter and compare the last bump's zero-load time against the CarSim traces. Measured wheel and body data are still needed for real-car validation.
