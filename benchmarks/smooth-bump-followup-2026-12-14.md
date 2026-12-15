# Lab suspension · smooth and sharp bumps · 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

**The revised Lab damper reduced body movement and kept all four center traces on the road through the smooth course.** At 120 Hz, peak heave dropped 12.3% on the smooth lane and 23.3% on sharp steps. Peak sharp-lane acceleration fell another 34.7% from the [previous rolling-contact build](suspension-contact-comparison-2026-12-14.md).

Paired measurements (`builds/tests/contact-710121/reference-relief.csv`) · By obstacle (`builds/tests/contact-710121/ride-by-obstacle.csv`) · Repeat hashes and run IDs (`builds/tests/contact-710121/relief-repeats.csv`)

## What the traces showed

In the previous smooth 120 Hz run (`builds/tests/contact-710121/reference/step_smooth_120.json`), the front suspension compressed as the tires climbed the 75 mm bump. The body kept rising after the crest. Front support fell to zero around actor X = 74.00 m. About 58 ms later the wheels reached full extension and the center rays missed the road. The center rays also missed briefly at the rear. Counting only missed rays hides unloaded intervals while a tire still touches the road.

I tested two passive [damper curves](../unreal/CarSim/Source/CarSim/TireContact.h). Both retained the garage setting below 0.12 m/s of shaft speed and reduced the rate at which compression force rises above that speed. The first increased rebound damping without a high-speed relief stage. Smooth-lane heave fell to 3.89 cm at 120 Hz and the center rays stayed on the road, but front time under 1 N increased at all three rates. On the 50 mm bump at 120 Hz it increased from 33 to 50 ms. First trial (`builds/tests/contact-710121/reference-tuned.csv`)

The selected curve uses more front compression damping than the first trial and eases rebound resistance above 0.50 m/s. Across the whole smooth lane, the front tires now spend 117 ms below 1 N instead of 142 ms. This trade gives up some of the first trial's heave reduction. Both revisions were tested as complete curves, so the final improvement cannot be attributed to one parameter alone.

| At 120 Hz and 30 km/h | Smooth before | Smooth after | Sharp before | Sharp after |
|---|---:|---:|---:|---:|
| Peak body heave, cm | 4.84 | 4.24 | 5.30 | 4.07 |
| Peak pitch excursion, ° | 2.15 | 1.77 | 2.30 | 1.53 |
| Vertical acceleration peak, m/s² | 8.01 | 7.68 | 19.43 | 12.69 |
| Vertical acceleration RMS, m/s² | 2.15 | 2.09 | 2.67 | 1.93 |
| Peak corner support, kN | 6.55 | 6.29 | 22.00 | 16.33 |
| Missed road contact, front / rear ms | 50 / 75 | 0 / 0 | 117 / 175 | 67 / 42 |
| Load below 1 N, front / rear ms | 142 / 183 | 117 / 142 | 158 / 183 | 108 / 67 |

Times are cumulative per wheel, shown for the left side. Load below 1 N includes missed contacts. Smooth-lane time below 10% of each tire's static load also improved from 167/200 ms to 142/158 ms. The measurements describe the simulator's wheel support and center rays. They cannot establish physical wheel lift on a real car.

**Individual obstacles.** At 120 Hz the 75 mm smooth bump improved from 108/125 to 75/83 ms below 1 N. The 50 mm bump still cost one additional front sample, from 33 to 42 ms. The rear stayed at 58 ms. The 25 mm smooth bump's filtered acceleration peak increased from 3.24 to 3.39 m/s², even as heave decreased. All three sharp-bump peaks improved. The published sharp-bump window is too short for the proposed settling rule. In auxiliary telemetry up to X = 85 m, settling changed from 0.967 to 0.975 s, one sample later.

## Rate and repeat checks

| Hz | Smooth heave, cm | Smooth peak, m/s² | Sharp heave, cm | Sharp peak, m/s² |
|---|---:|---:|---:|---:|
| 120 | 4.84 → 4.24 | 8.01 → 7.68 | 5.30 → 4.07 | 19.43 → 12.69 |
| 240 | 4.72 → 4.15 | 7.68 → 7.49 | 5.17 → 3.94 | 18.20 → 12.37 |
| 480 | 4.64 → 4.07 | 7.51 → 7.38 | 5.09 → 3.86 | 17.79 → 12.05 |

The final 240 to 480 Hz change was −1.46% on smooth and −2.57% on sharp, within the 5% gate. Each cell uses the original 10 Hz filter at the run's native rate. The controller also runs at that rate. The sharp 120 Hz gain is measured against the previous rolling-contact model. For context, the original point model peaked at 31.50 m/s².

## Verification

**Unreal runtime.** Both builds passed all 39 original cases and eight extra checks per build. The extra cases covered geometry, smooth bumps, expected rejection of unsupported suspension settings, spring and skidpad comparisons, garage workflow and dirt pad.

- Three fresh launches per lane and rate produced byte-identical sample files within each build. Heave, pitch, missed contact and cumulative time under 1 N improved on each wheel across all six rate cases, three mesh densities and four entry phases. Every final smooth case recorded zero missed contacts. Sharp peak acceleration, RMS and peak corner force decreased at all three rates.
- Maximum change in static corner load was 0.017%. The largest skidpad change across acceleration, yaw, steering and roll was 0.132%, within the 1% guard. The 11.908 km automated hill runs took 339.185–339.186 s with no recoveries across six climbs. The hill geometry check passed 29,775 probes. Street-tire braking distance shortened by 0.7 cm on pavement and 3.9 cm on gravel. Racing and Dirt braking distances were unchanged.
- No missed center ray carried a reported load in the facility traces. The lowest signed support was −0.0041 N, within the −0.1 N tolerance. As a consistency check, I inferred the low-speed damping coefficient from the traces and reconstructed spring plus damper support from travel. The largest absolute disagreement (`builds/tests/contact-710121/relief-forces.csv`) was 0.32 N or less across the six final rate cases. This checks consistency within CarSim.

**Build and source checks.** Win64 Shipping and Editor builds succeeded. The Editor build reported existing float conversion warnings in the HUD. The [C++17 damper tests](../scripts/test_tire_contact.cpp) cover both knees, both axles, rate consistency, passive force direction, unloading and zero damping. MSVC contact, tire response and differential tests passed, as did the Node browser suite, shared assets, venue builder, RallyKit, stage importer, venue validation and source-only launcher check. No graphical driving or macOS run was performed.

## Conditions and evidence

- Rebuilt CarSim at `c3b7b8c` with existing local changes, UE 5.8.4-58902052 Win64 Shipping. A fresh 39-case run of the previous build matched all 23 archived facility sample files. Of 38 package files, only the executable changed. Previous hashes (`builds/tests/contact-710121/after-files.csv`) · Final hashes (`builds/tests/contact-710121/relief-files.csv`)
- Smooth rate case `F9D06FF0` → `16FBA41E` and standard sharp case `E9C96915` → `F0715701`. Actor X = 42–83 m, world Z center-of-mass acceleration, X forward, Y right. Both lanes use 25, 50 and 75 mm obstacles. Smooth bumps are 2 m raised cosines. Sharp bumps are 0.60 m rectangles. The per-obstacle CSV splits the window at X = 53 and 68 m.
- The [unchanged setup](../configs/baseline_setup.json) uses Racing tires, Sport balance, 1,120 kg, 58% front weight, 50 kN/m direct springs, 0.45 dimensionless damping ratios and 8/12 cm bump/droop. The [slopes and relief speed](../configs/parameter_provenance.json) are simulator estimates. A simplified vertical and pitch model helped select trial curves. The reported measurements come from Unreal. The normal compliant hill profile retains its own damper and springs. The test-only hill base suspension uses the Lab curve. The road, tire profile, grip coefficients, browser model and timing windows are unchanged.
- Following the Chrono review (`../racing-research/docs/chrono-vdrift-review.md`) at Racing Research `60afa02` with local changes, I kept the protocol (`../racing-research/experiments/bump.md`) fixed and checked timestep sensitivity. Chrono pin `9faf13dd8f11` supplied design guidance through source review. No external simulation or real-car validation was performed. The model still has no independent vertical wheel mass or tire deflection.
- **Research follow-up.** Compare the two Lab response curves on 25/50/75 mm raised cosines at 20, 30 and 40 km/h. Match static loads and the 0.325 m tire radius. Log wheel and body motion, suspension speed, normal load and contact at 240 and 480 Hz. Report time under 1 N and 10% of static load per obstacle, especially front unloading over 50 mm. Include measured damper curves and unsprung masses if available.

## Reproduction with the original local files

Use the test runner (`builds/tests/contact-710121/run.ps1`) with fresh output names and `-PackageName relief`. The final Lab run records `lab_rebound_relief_v1`. Add `-Extra "-CarLinearRide"` to recover the previous rolling-contact behavior. The nine linear control CSVs matched the previous executable exactly. Run the following from the CarSim root to verify these local results.

```powershell
$work = 'builds/tests/contact-710121'
python -B "$work/relief_analysis.py" reference relief
python -B "$work/ride_verify.py" relief
python -B "$work/ride_obstacles.py"
python -B "$work/ride_forces.py" reference relief
```
