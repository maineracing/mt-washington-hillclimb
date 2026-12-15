# Front tire unloading over the 50 mm smooth bump

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

**Both front tires stayed above 10% of their static load throughout the middle bump.** At 120 Hz the minimum rose from zero to 382 N per tire. The Lab car retained the [previous smooth and sharp bump gains](smooth-bump-followup-2026-12-14.md). These results are from packaged Unreal simulations at 30 km/h.

All paired measurements (`builds/tests/contact-710121/prior-bypass.csv`) · Results by obstacle (`builds/tests/contact-710121/front-by-obstacle.csv`) · Run IDs and repeat hashes (`builds/tests/contact-710121/bypass-repeats.csv`)

## What happened

In the previous run (`builds/tests/contact-710121/prior/step_smooth_120.json`) both front rays continued hitting the road. Around actor X = 59.11 m, spring compression had fallen to about 5.81 cm while the damper was extending at 0.64 m/s. The spring supplied roughly 2,906 N. The old damper requested about 3,057 N in the opposite direction. The existing unilateral support limit correctly set net support to zero. This happened for five consecutive samples.

The [new curve](../unreal/CarSim/Source/CarSim/TireContact.h) opens the front rebound bypass earlier as the spring unloads. Its transition speed is 0.45 times spring force divided by the native damping coefficient, bounded between 0.12 and 0.50 m/s. In the example above the transition moves from 0.50 to about 0.39 m/s. The curve still allows complete unloading. Compression damping, rear damping, travel limits, tire geometry, grip, terrain, the hill car's compliant suspension and browser physics are unchanged.

I tried 0.50 first. It restored positive load but left both front tires below 10% of static support for 50 ms at 120 Hz. I selected 0.45 because it cleared both thresholds while keeping full-lane body movement and acceleration close to the previous build. These are [tuning assumptions](../configs/parameter_provenance.json), without vehicle measurements.

## Measured result

The middle obstacle is a 50 mm high, 2 m long raised cosine. The analysis uses the existing X = 53–68 m section. Each front corner supports about 3,188 N at rest. The table uses milliseconds per front wheel and the 10 Hz filtered vertical acceleration of the center of mass.

| Rate | Time below 1 N | Time below 10% static | Minimum load | Acceleration peak | Before / after run prefixes |
|---|---:|---:|---:|---:|---|
| 120 Hz | 41.7 → 0 ms | 50.0 → 0 ms | 0 → 382 N | 6.247 → 5.541 m/s² | 0F546C4C / 7CF66CC8 |
| 240 Hz | 37.5 → 0 ms | 50.0 → 0 ms | 0 → 412 N | 6.159 → 5.454 m/s² | 79F5CACF / C3FD691B |
| 480 Hz | 31.3 → 0 ms | 45.8 → 0 ms | 0 → 429 N | 6.109 → 5.407 m/s² | 2FFB2949 / 674AFCB8 |

**Tradeoffs at 120 Hz.** Heave over the middle obstacle rose from 2.54 to 2.58 cm. The rear tires still spent 58 ms below 1 N there. Over the full smooth lane, front time below 1 N fell from 117 to 67 ms. Those remaining 67 ms occurred on the 75 mm obstacle. A geometric hit can occur even when the wheel carries zero load.

| Full lane at 120 Hz | Previous | Updated |
|---|---:|---:|
| Smooth peak heave | 4.244 cm | 4.271 cm |
| Smooth peak pitch | 1.774° | 1.780° |
| Smooth acceleration peak | 7.678 m/s² | 7.683 m/s² |
| Smooth acceleration RMS | 2.086 m/s² | 2.058 m/s² |
| Sharp peak heave | 4.070 cm | 4.078 cm |
| Sharp acceleration peak | 12.689 m/s² | 12.692 m/s² |
| Sharp road misses per front / rear tire | 67 / 42 ms | 67 / 42 ms |

The original point-contact sharp peak was 31.50 m/s². Auxiliary settling remained 0.975 s. The official window still gives too little dwell to report settling.

## Checks and limits

**Unreal runtime.** All 39 original tests and eight additional checks passed on each build. Three launches per lane and solver rate gave identical samples within each build. Across three solver rates, three mesh densities and four entry timings, the minimum front load over the 50 mm bump was 376.6 N. No wheel lost geometric contact anywhere on the smooth lane. Full-lane heave, pitch, peak acceleration and RMS stayed within the 1% upper guard. Doubling from 240 to 480 Hz changed filtered peaks by −1.43% on smooth and −2.29% on sharp.

Static loads were unchanged. Skidpad changes stayed below 0.02%. All six hill runs finished in 339.185–339.190 seconds with no recovery. Racing tire braking on pavement shortened by 9.3 mm. The other five tire and surface combinations matched. The minimum signed support was −0.0039 N within the −0.1 N tolerance. Zero load was reported on all missed center rays in the facility samples. Independent force reconstruction (`builds/tests/contact-710121/bypass-forces.csv`) from travel and inferred low-speed damping agreed within 0.33 N.

**Control runs.** The primary baseline used the archived executable, whose 23 new facility CSVs matched its previous samples exactly. The fixed-relief switch in the new executable reproduced all five 120 Hz controls byte for byte. At 240 and 480 Hz the four traces differed by at most 0.000485 m/s² filtered acceleration and 3.60 N reported tire load, with identical contact flags. All 13 earlier linear, point and legacy control files matched.

**Build and source checks.** Windows Shipping and Editor builds passed. The [MSVC contact test](../scripts/test_tire_contact.cpp) checks the force at a known light load, monotonic support versus travel, genuine unloading, low-speed behavior, rear isolation and rate consistency. The differential and tire-response tests, browser suite, shared assets, venue builder, RallyKit, stage importer, venue validation and source-only launcher check passed. No macOS, graphical driving, external solver or instrumented car test was run.

**Evidence.** CarSim `c3b7b8c` with local changes, Unreal 5.8.4-58902052 Win64 Shipping. The previous package (`builds/tests/contact-710121/relief-final-files.csv`) and updated package (`builds/tests/contact-710121/bypass-final-files.csv`) differed only in the executable. I used the Racing Research review (`../racing-research/docs/chrono-vdrift-review.md`) at `60afa02` with local changes and Chrono pin `9faf13dd8f11` to guide the timestep and input checks. The original protocol (`../racing-research/experiments/bump.md`) window remained X = 42–83 m. Unreal uses centimeters, X forward, Y right and Z up. The [setup](../configs/baseline_setup.json) retains Racing tires, Sport balance, 1,120 kg, 58% nominal front weight, 50 kN/m direct springs, dimensionless damping ratios of 0.45 and 8/12 cm bump/droop. The new relief ratio is independent of the damping ratio.

**Follow-up for Racing Research.** Compare fixed and load-dependent relief on the same raised cosine at 20, 30 and 40 km/h. Match static corner loads, spring rates and tire radius. At 240 and 480 Hz record travel, damper speed and force, normal load, heave and pitch. Compare time below 1 N and 10% of static load on both axles, including the 75 mm obstacle. Measure a real damper curve and unsprung masses before treating the simulated loads as physical predictions.

## Reproduction with the original local files

Use the local runner (`builds/tests/contact-710121/run.ps1`) with fresh output names and `-PackageName bypass`. The default is `lab_rebound_relief_v2`. Add `-Extra "-CarFixedRelief"` to exercise the previous curve. In the CSVs `prior` names the previous build, `load` the 0.50 trial and `bypass` the selected 0.45 build.

```powershell
$work = 'builds/tests/contact-710121'
python -B "$work/front_analysis.py" prior bypass
python -B "$work/front_verify.py"
python -B "$work/front_obstacles.py"
python -B "$work/front_forces.py" prior bypass
```
