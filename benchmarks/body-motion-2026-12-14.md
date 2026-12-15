# Lab body movement and tire contact · 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

**The new Lab suspension more than reversed the small rise in body travel after the [front tire update](front-unloading-2026-12-14.md).** At 30 km/h and 120 Hz, peak body rise fell by 1.60 mm over the smooth lane and 4.56 mm over sharp steps. Front tire support over the middle smooth bump improved from a minimum of 382 N to 507 N per wheel.

Paired measurements (`builds/tests/contact-710121/start-ride3.csv`) · Results by obstacle (`builds/tests/contact-710121/heave-by-obstacle.csv`) · Three-run hashes (`builds/tests/contact-710121/ride3-repeats.csv`)

## Why the body rose

At actor X ≈ 59.11 m on the 50 mm smooth bump, the previous front bypass restored about 463 N of support per tire near peak body height. The extra support helped the tires stay loaded as the suspension extended. The same reaction pushed upward on the chassis. Peak rise on that obstacle went from 2.54 to 2.58 cm. The revised curve brings it back to about 2.54 cm.

The [new curve](../unreal/CarSim/Source/CarSim/TireContact.h) adds front rebound resistance early in the stroke, when the spring is loaded. Relief starts earlier as the spring unloads so the wheel can follow the road. Above the first damper knee, compression force builds a little more slowly at the front and more gradually at the rear. This reduces the pitch reversal as the rear axle reaches the obstacle. I used a simplified heave and pitch model to screen settings and tested the complete curve in Unreal. These tests establish the combined effect.

| Parameter | Previous v2 | New v3 |
|---|---:|---:|
| Front / rear compression slopes | 0.70 / 0.25 | 0.68 / 0.15 |
| Front / rear rebound slopes before relief | 2.0 / 2.0 | 2.4 / 2.0 |
| Front relief speed as a fraction of spring force divided by native damping coefficient | 0.45 | 0.375 |

Each slope multiplies only the excess shaft speed in its interval. The 0.12 m/s knee, 0.50 m/s maximum relief speed, 0.25 relief slope, garage inputs, tire profile and nonnegative support limit are unchanged. The [parameters](../configs/parameter_provenance.json) are tuning estimates. The compliant hill car retains its separate curve. Terrain, tire grip and the browser model did not change.

## Matched Unreal results

All figures below use the same 42–83 m window. Heave is the peak vertical displacement of the center of mass from rest. Pitch is the peak excursion from rest. Acceleration is world vertical center-of-mass acceleration filtered at 10 Hz.

| Lane | Hz | Heave, cm | Pitch, degrees | Acceleration peak, m/s² | Run prefixes before / after |
|---|---:|---:|---:|---:|---|
| Smooth | 120 | 4.27 → 4.11 | 1.78 → 1.71 | 7.68 → 7.61 | E60F9E0A / F33A1C47 |
| Smooth | 240 | 4.17 → 4.01 | 1.75 → 1.68 | 7.49 → 7.45 | CC72F954 / D7B87E9F |
| Smooth | 480 | 4.10 → 3.93 | 1.74 → 1.67 | 7.38 → 7.37 | 0876D17C / B3F7B81A |
| Sharp | 120 | 4.08 → 3.62 | 1.54 → 1.38 | 12.69 → 12.49 | 27517C7C / DDB40BC7 |
| Sharp | 240 | 3.93 → 3.49 | 1.48 → 1.32 | 12.33 → 12.11 | 66A4AD5D / D550D1D8 |
| Sharp | 480 | 3.86 → 3.42 | 1.46 → 1.31 | 12.05 → 11.82 | 5FB7AC47 / BB2FB82F |

**Contact at 120 Hz.** Time with no road hit on the sharp lane fell from 67 ms per front wheel and 42 ms per rear wheel to zero. A wheel can still carry negligible load while touching the road. Time below 1 N fell from 92/67 ms to 50/50 ms front/rear on the sharp lane and from 67/142 ms to 50/142 ms on the smooth lane. Both front tires stayed above 10% of static support on the 50 mm smooth bump. Their minimum loads at 120/240/480 Hz were 507/539/556 N.

**Tradeoff.** Over the 25 mm smooth bump, heave decreased from 1.31 to 1.26 cm at 120 Hz but the local acceleration peak increased from 3.39 to 3.45 m/s². The increase was about 0.06 m/s² at all three rates. The full-lane filtered RMS decreased from 2.058 to 2.051 m/s² on smooth bumps and from 1.923 to 1.793 m/s² on sharp bumps at 120 Hz. Auxiliary pre-braking settling remained 0.975 s. The official window still provides only 0.175 s in band, short of the 0.25 s dwell requirement.

## Verification

**Unreal runtime.** All 39 original tests and eight extra checks passed on each build. Three launches at every lane and rate produced identical CSVs within each build. Doubling from 240 to 480 Hz changed the smooth peak by −1.11% and sharp peak by −2.37%, within the 5% limit. Heave and pitch dropped across all three rates, three mesh densities and four entry timings. There were zero missed wheel traces on both lanes. One shifted entry timing raised the smooth peak by 0.62%. The lowest front support on the middle smooth bump across all cases was 505 N.

Static corner loads changed by at most 0.033% and skidpad acceleration, steering, yaw and roll by at most 0.041%. All six automated hill climbs finished in 339.185–339.190 seconds with zero recoveries. Road geometry passed all 29,775 probes. Minimum signed support was −0.0041 N, inside the −0.1 N tolerance. Reconstructing the forces from travel (`builds/tests/contact-710121/ride3-forces.csv`) gave a maximum discrepancy below 0.45 N across the six updated rate cases.

**Comparison controls.** The fresh baseline matched all 23 archived facility sample files. The 31 additional test-switch runs passed. The v2 switch reproduced the previous settings with small numerical differences. On the bump tests its maximum per-sample filtered acceleration difference from the previous executable was 0.00006 m/s². On the left skidpad a brief load dip occurred one sample earlier. The primary comparison uses the archived executable and fresh launches.

**Build and source checks.** Win64 Shipping and Editor builds passed. The [damper test](../scripts/test_tire_contact.cpp) verifies both axles, transitions, force direction, unloading, low-speed response, older curves and four step rates. MSVC C++17 contact, differential and tire response tests passed, along with browser driving, shared assets, venue builder, RallyKit, stage importer, venue validation and source-only launcher checks.

## Reproduction and limits

CarSim `c3b7b8c` with existing local changes, Win64 Shipping UE 5.8.4-58902052. The baseline package (`builds/tests/contact-710121/bypass-heave-files.csv`) and updated package (`builds/tests/contact-710121/ride3-heave-files.csv`) differed only in the executable. The [setup](../configs/baseline_setup.json) used Racing tires, Sport balance, 1,120 kg, 58% front weight, 50 kN/m direct springs, 0.45 dimensionless damping ratios and 8/12 cm bump/droop. Unreal uses centimeters, X forward, Y right and Z up. Heights were 25, 50 and 75 mm. Raised cosines were 2 m long and rectangles 0.60 m.

Following the Racing Research review (`../racing-research/docs/chrono-vdrift-review.md`) at `60afa02` with local changes and Chrono pin `9faf13dd8f11`, the original measurement window (`../racing-research/experiments/bump.md`), setup and filtering stayed fixed. Timing checks cover three native rates, so controller sampling and obstacle entry phase also vary. The small differences in smooth-lane acceleration are within the scale of timestep sensitivity. No external solver, instrumented car, macOS or graphical driving test was run.

Use the local runner (`builds/tests/contact-710121/run.ps1`) with unique output names and `-PackageName ride3`. The default Lab curve is `lab_rebound_relief_v3`. The test-only `-CarDamperV2` switch selects the previous curve. The paired data uses `start` for the previous executable and `ride3` for the new one. To verify the local data from CarSim's root, run the following.

```powershell
$work = 'builds/tests/contact-710121'
python -B "$work/heave_analysis.py" start ride3
python -B "$work/heave_verify.py"
python -B "$work/heave_obstacles.py"
python -B "$work/heave_forces.py" start ride3
```

**Racing Research follow-up.** Repeat the 25 and 50 mm raised cosines at 20, 30 and 40 km/h using the same static loads and tire radius. At 240 and 480 Hz vary front rebound and rear compression separately. Capture wheel load, piston speed, acceleration, heave, pitch and time under 10% static support. Compare the extra 25 mm acceleration against the effect of entry phase. Real suspension data would be needed to validate the estimates.
