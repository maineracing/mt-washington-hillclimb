# Mini Rally forest road

Use **F1** for fresh ground. Take two runs over the first straight, pressing **R** between them. Drive about two metres to the right of center on the first pass so the new tracks stand apart from the initial grooves. Look for a darker pair on the right when you return. The first 6 m around the start can show prints but are protected from deformation. Cross the running line in a bend to feel the raised lip, then run along the groove. **F3** rejoins the course without grading it. Wear stays in memory until the course is selected again or the game closes.

For a repeatable setup comparison, select Mini Rally afresh before each attempt. For a wear comparison use **R** between passes. Record both in **Pro**, choose **Road** in the [telemetry viewer](telemetry.md), and align by distance. Positive wear is additional sinkage in millimetres. The initial grooves already exist on the first pass.

## Road Wear

Open **Esc → Tracks** and highlight **Mini Rally**. Click **Road Wear** or use **W** or controller **X**. The choice is saved separately from the car setup and defaults to on. **Off** immediately restores the original collision heights and grip and hides accumulated prints, gravel ridges and temporary tire marks. The underlying grooves, washouts, gravel and soil are still present. Dust still rises. Driving with the option off leaves the ground unchanged. Turn it on again and resume to recover the previously worn surface. Selecting a fresh course with **F1** clears that history even while wear is off. Only the preference survives a game restart.

## Implementation

- [MiniRallyPrints.h](../unreal/CarSim/Source/CarSim/MiniRallyPrints.h) stores tire coverage at 4 cm intervals across the road out to ±5.4 m. The 28 cm tires usually span seven samples. Contact load, slip, tire width and surface control the mark. Sliding across the road fills the area swept by the tire. Repeated passes darken toward a limit. The print and loose gravel arrays together use about 3.8 MiB for this loop, independent of lap count. Only covered areas and the initial grooves generate extra triangles. They follow the current road mesh and have no collision. The short-lived particle and decal effects still cover the immediate area behind the car.

- The 930.8 m loop, centerline, timing width and gravel/soil boundaries are preserved. The new road has a separate ghost signature. Previously saved laps stay on disk. New ghosts can still compare laps on differently worn lines.
- [MiniRallyRoad.cpp](../unreal/CarSim/Source/CarSim/MiniRallyRoad.cpp) builds a crowned road with paired grooves that wander through bends, raised lips, corrugations and uneven, one-sided washouts. Road vertices are about 32 cm apart along the course and 20 cm across the driving surface. Unreal world coordinates are in cm with Z up. The profile calculations use metres. Rendered and collision heights use the same vertices. The thin strips of darker aggregate only add detail.
- [rally_gravel.mjs](../scripts/rally_gravel.mjs) generates a four-metre tile of angular mineral fragments over a bed of fine soil. A separate texture supplies the surface normals. [build_rally_material.py](../scripts/build_rally_material.py) imports the fields and connects the material in Unreal. The shader mixes particle coverage, compacted soil, local shading and the original gravel-to-soil transition. The rock pattern remains fixed when a road segment gets updated. Exposed chips use the cumulative distribution across the road to follow the moving gravel. Raised edges expose more angular fragments.
- A separate loose layer starts at one relative unit per 4 cm cell. A loaded tire moves a fraction of each swept cell toward the closest tread edge. Five cells on either side receive the displaced material. Saturated banks and road edges leave unplaceable gravel at its source. A subsequent tire can sweep a bank in a different direction. Sliding moves more material, and the soil section has less loose aggregate. The visible pebbles retain their order within the layer as it moves. The original contact model still supplies physical cut depth, raised edges and grip. Individual pebbles have no collision.
- A moving tire stamps each crossed row using normal load and slip speed. The model skips jumps, teleports and stationary contacts. New cuts saturate at 18 mm on gravel and 34 mm on soil. Displaced ridges are capped at 9 mm. Once the car is clear, a short section is updated in place. The next pass feels the change. There is no terrain file written to disk.
- A per-wheel multiplier represents the packed line, loose shoulders, pockets and moved aggregate. It affects tire force limits and lateral response. The multiplier supplements the existing tire/material settings. This is a bounded simulation of road wear. It does not simulate individual stones, water flow, soil mass conservation or chassis damage.
- [CarRally.cpp](../unreal/CarSim/Source/CarSim/CarRally.cpp) clears all legs of the loop when placing the forest and granite. Tree centers start at least 10.2 m from the course centerline, rock centers at least 10 m. Cone pairs moved from ±4.2 m to ±5.8 m. Roadside posts, chevrons on posts and tape were removed. The checkered gate supports moved out to ±7.65 m.
- Low-rebound collision shapes follow the trunks and the interior of the boulders. Only the vehicle body hits them. The suspension can follow the ground under foliage. The gate feet are solid. Small gravel chips, grass and branches remain decorative. A glancing hit may slide or deflect the car. The collision solver handles the impulse.

## Road lookup and HUD

The road index groups every sixteenth centerline row into 8 m squares using
local X and Y in metres. Each square includes the coarse samples from all eight
neighbours in their original order. A winner less than 8 m away beats every
omitted coarse sample. Otherwise the search checks the full coarse set before
refining the same 33 rows around the winner. The closing duplicate, tie order
and 6.5 m cutoff match the original search. The index is read-only after road
construction. Wear changes cell heights and grip while row centers stay fixed.

The HUD keeps 129 local map points per route and spline revision. Resizing
repositions the map, and the moving marker still samples the spline directly.
Bend calls use live headings when the car is moving fast enough to show them.
The HUD also reuses bold fonts by pixel size and wraps garage and trace messages
again when the text or available width changes.

## Verification

[The grid test](../scripts/test_rally_grid.cpp) compares each indexed result
with the original lookup on a synthetic crossing loop, including negative
coordinates, cell boundaries, off-road points and ties. It counts distance
evaluations and checks that the new search uses less than a third as many on
that fixture. For local timing, compile with optimization and assertions enabled
and pass `--benchmark` to the test executable.

After building the Windows editor, run
`.\platforms\windows\Test-Drive.ps1 -ProTelemetry -Tests hud_cache,rally_ground,rally`.
The HUD test requires one map build over 120 unchanged frames, identical map
vertices, refresh on a spline edit or replacement, and no repeated text
measurements for an unchanged garage message. Compare the lap, road wear and
grip with the same preset and logging mode on the baseline build.

The `rally_ground` test measures the loose layer in the right wheel path and on both sides, once per pass. It requires progressive clearing and growth of both banks. A third pass with wear off must leave the original collision height and grip intact, with no accumulated marks. Turning wear back on must recover the previous height, print and loose layer. A C++ source check tests redistribution across existing banks and bounds on the total loose material.

The `rally_ground` test also checks that the second pass leaves a stronger print than the first, an undriven lane stays clean, rejoining preserves the print and reselecting the course clears it. The `rally` test probes the first straight again after a complete lap. For a visual comparison use `-CarTest=preview -CarPreview=rally` and `-CarTest=preview -CarPreview=rally_prints`. The second preview starts 2.1 m right of the normal line, drives 57 m, resets the car to clear temporary decals and captures the same chase view. Add `-CarRoadDetail` to both for a fixed close-up. On the second preview, `-CarPasses=5` repeats the pass five times. Add `-CarFixedRoad` to check the fixed surface. Use `-CarPreview=rally_drive -CarPreviewSoil` to capture the dirt sector.

Run `.\platforms\windows\Test-Drive.ps1 -Packaged -ProTelemetry -Tests venues,rally,rally_ground`. Omit `-Packaged` for the editor. The road test probes the physical mesh at 30 m, 80 cm right of center. It requires both passes to deepen the groove, a matching grip-grid reading, preserved deformation on rejoin and restoration to within 0.1 mm on reselect. It checks a clear path beside a tree and rock, then launches the car at each. It requires an actual impact and a horizontal speed below 1.5 m/s at 0.55 s from launch without passing through the obstacle.

Windows Shipping runs on 14 December 2026 used the same control points, test AI and 120 Hz logger. Local batches `mini-rally-1214/base1` through `base3` used build `3ECDF4D7`. Batches `after1` through `after3` used `1EBD8DDD`. Results use the first lap excluding the first two seconds of settling. The acceleration value is RMS of the Pro vertical body channel. It is not the filtered peak used by the separate bump experiment.

| Condition | Lap time | Vertical RMS | Largest centerline error |
| --- | ---: | ---: | ---: |
| Racing, Sport, ABS High, TC Auto before | 103.832 s | 0.0957 g | 0.974 m |
| Same after | 103.832 s | 0.1258–0.1259 g | 0.967 m |
| Dirt, Sport, ABS and TC off before | 103.499 s | 0.0963 g | 0.975 m |
| Same after | 103.499 s | 0.1255 g | 0.969 m |

The Dirt/Sport comparison used the 670 HP profile and automatic brake bias. Its 30 m probe measured 2.37 mm of new wear after one pass and 4.42 mm after two. The Lab car also completed the course and impact checks. These speed-controlled AI runs test consistency. They do not establish maximum pace.

Shipping build `4FD07CF8` checks horizontal exit speed in all directions. In the `mini-rally-1214/final` runs, both cars approached at 64.8 km/h. The 670 HP car had 0.34 km/h left after the trunk impact and 0.024 km/h after the rock. The Lab car had 0.76 and 0.019 km/h left respectively. These are direct hits, with an unobstructed offset sweep beside each target.

### Visible track history

The 14 December 2026 `rally-tracks-1214` batches used the same 670 HP car with Dirt tires, Sport balance, automatic brake bias and both assists off. Three runs each on `4FD07CF8` (control) and `1D4983E4` (visible prints) produced the same lap time range of 103.499–103.532 s. Vertical RMS was 0.1255–0.1256 g before and 0.1255 g after. Physical wear after two passes at the probe was 4.410–4.424 mm before and 4.415–4.427 mm after.

On the new build the stored coverage at the probe went from 0.435 to 0.682 after two passes. It stayed at 0.682 on rejoin and returned to zero on course selection. The untouched lane measured zero. The independent full-lap tests retained 0.435–0.439 of coverage at the probe. This normalized value controls the drawing only. Use the **Road** channel in Pro telemetry for physical wear.

The off-center preview shows the tracks on the right after a reset. Use `-CarPreview=rally_drive` and `-CarPreview=rally_lap` to compare the same bend at 12 s into laps one and two. The second shot shows a continuous pair of marks through the bend. The flying lap reaches a slightly different camera position at the same elapsed time.

### Gravel and the fixed road

The `gravel-1214` comparison used three new Windows Shipping runs per build, from `1D4983E4` to `2FDCEA25`, with the 670 HP car on Dirt/Sport, both aids off, automatic bias, 1,120 kg and 58% front mass. The scripted 930.8 m lap took 103.499–103.532 s before and 103.465–103.532 s after. Vertical RMS on the same 120 Hz window varied from 0.1254–0.1256 g before to 0.1255–0.1258 g after. These timings reflect speed-controlled driving.

At the 30 m probe, the first run on the updated build returned the following normalized loose layer values. Each edge is the highest sampled level between 16 and 40 cm from the probe.

| Pass | Wheel path | Left edge | Right edge | Rut depth added |
| --- | ---: | ---: | ---: | ---: |
| Fresh | 1.000 | 1.000 | 1.000 | 0 mm |
| One | 0.625 | 1.402 | 1.402 | 2.38 mm |
| Two | 0.393 | 1.655 | 1.655 | 4.41 mm |
| Third with wear off | 1.000 | 1.000 | 1.000 | 0 mm |

The fixed run returned the original grip multiplier of 1.02845. Restoring wear recovered the second pass to within 0.1 mm. The packaged menu and controller tests passed in batch `620eb580`. Build `0B27322A` corrected the dirt preview trigger to exclude the timing seam. All eight installed checks passed again in `21898f71`. In separate 1440 × 900 renders of the opening straight, a fixed grid sampled over the road showed a mean absolute green-channel change from fresh ground of 0.83 levels with wear off after three passes, 9.75 with wear on after one, and 19.34 after five. This image difference checks that the effect is visible at a fixed camera position.

## Evidence and next measurement

Print contrast, particle sizes, the rate of lateral transport, and the gravel-to-soil difference are estimates. To calibrate them, Racing Research could record fixed-exposure images of the same gravel and soil lanes before driving and after one, two and five passes at fixed speed and tire pressure. Synchronize wheel load and slip with the images. Measure visible track width and brightness relative to adjacent undisturbed ground for both rolling and sliding tires.

Racing Research at `60afa02`, `benchmarks/bump.md` batch `b39b2980` and `specifications/bump.md`, guided repeat runs and time-stamped suspension measurements. The original bump measurement and window are unchanged. The [setup](../configs/baseline_setup.json) and [provenance](../configs/parameter_provenance.json) describe assumed mass, weight distribution, suspension and 32.5 cm tire radius. The research checkout contains no measured Mini Rally soil deformation or impact response. Cut rates, compaction, washout severity and obstacle shape approximations are tuning assumptions.

For a follow-up, measure cross sections on matched gravel and soft soil before driving and after one, two and five passes. Hold speed, tires, pressure, axle loads and line fixed. Compare coasting and braking passes using wheel speed, suspension travel, lateral position and synchronized IMU readings. Compare the measured rut floor, ridge height and change in grip with the simulated road. Use existing instrumented crash data to check impact rebound separately.

## Check Mini Rally obstacle placement across platforms

Run a locally built game executable on each platform with the same source and assets. Use a new writable profile path for each run and an empty stage directory. Supply these arguments after replacing the paths with absolute local paths.

```text
-Deterministic -nullrhi -unattended -nosound -CarTest=rally_balance -CarLogEveryFrame -SceneryAudit -UserDir="<profile>" -CarReportPath="<profile>/result.json" -RallyStageDir="<empty directory>"
```

Require `passed=true` in the JSON and check the physics CSV for tree or boulder impacts. The optional audit writes `Saved/scenery.csv` under the profile. It records the actual trunk and boulder collision boxes in insertion order, with course-local positions in metres, yaw in degrees and scale along each axis. Keep this file and telemetry outside the repository.

Run the comparison from the repository root with Python 3.9 or newer.

```sh
python3 -B scripts/check_scenery.py "<profile>/Saved/scenery.csv" "<reference>/Saved/scenery.csv"
```

It requires 4,230 trees and 660 boulders in order. Each axis may differ by up to 1 mm, yaw by 0.01° and scale by 0.0001. The one-file command checks the exact UE 5.8.4 Mac Development digest after newline normalization. Use the two-file check for different compilers. The survey's separate `forest.csv` groups visible trees by species and omits rocks.

Keep seed 381 and draw tree Y before X. Passing two draws from the same stream as function arguments makes the result depend on compiler evaluation order. Rejected placements change the draws used by later obstacles. When intentionally changing a layout, review both platforms and collision results before updating the reference.
