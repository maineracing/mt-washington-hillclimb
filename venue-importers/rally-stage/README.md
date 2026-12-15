# Optional gravel stages

A stage is a data file installed in the driver's home directory. The simulator discovers it at startup and constructs the course only when selected. The six built-in tracks, the base venue manifest and the standard cook stay independent of the stage. There is no whole-map import into Unreal Content.

## Drive Shag Pond

With the external `rally-maps` folder alongside the simulator, run the following commands from the simulator root. Use Python 3.10 or newer. The model importer uses Node.js 24 and can be skipped if RallyKit is already installed.

```powershell
python venue-importers/rally-stage/build.py ../rally-maps/Shag-Pond
node venue-importers/rallykit/import.mjs ../rally-maps
.\platforms\windows\VehicleLab.cmd build
.\platforms\windows\VehicleLab.cmd garage
```

In **Tracks**, select **Next**, **Shag Pond**, then **Drive**. With only Shag Pond installed, Next selects it immediately. The track uses your existing car and tires. Choose dirt tires for gravel. Accelerate to release the brake and cross the start. Press **R** for a complete restart, **F3** for recovery or **F4** at the grid to practice a sector. Use **Tab** for the garage.

- The 2021 practice layout has 1,605.365 m of timed gravel, about 56 m of approach and 80 m of runout. Timing uses horizontal distance along the reconstructed road. Start and finish boards are visual controls.
- Two simulator splits divide the road into thirds. The co-driver panel shows ten draft bends and crests from the forward notes. Both splits and notes are for simulation. The source describes the shakedown alignment and gates as estimates.
- With the [optional RallyKit library](../rallykit/README.md), the stage uses 36 visual props, including marshals, the start setup, roadside controls and finish equipment. Without it the road stays playable with built-in gantries. Terrain and road use the simulator's existing materials. The forest uses the exported tree positions and sizes with the simulator's tree species.
- The stage gets its own best times under `Saved/HillClimb/nefr-2021-shag-pond/forward/`, separate from Mount Washington. The existing record format checks the course geometry and split stations.

## Install, update or remove

The importer reads the original stage folder and adjacent RallyKit catalog. It writes one file to `~/MaineRacing/Stages/nefr-2021-shag-pond.mrstage` (on Windows, `%USERPROFILE%\MaineRacing\Stages`). It never changes the original exports. A new successful import replaces only the matching stage pack. Use `--check` to compare the installed bytes against the source without writing.

Move the file out of that folder and restart to remove the stage. Saved runs remain available. Use `--output <directory>` on the importer and `-RallyStageDir="<directory>"` on the executable for a separate development library. You need a simulator build containing the loader. An older downloaded game cannot load these files.

The pack contains no executable code. Discovery skips unsupported versions, damaged checksums and duplicate route keys. The optional RallyKit library lives separately under the game's Saved directory. The browser Venue Builder continues to edit the base manifest. Shag Pond's dressing comes from its own source exports.

## Data contract

The source [converter](build.py) and [runtime loader](../../unreal/CarSim/Source/CarSim/CarRallyStage.cpp) support open gravel layouts in the RallyKit export format. Keep directory names readable, stage IDs stable and course coordinates in local east, north and up metres. The route key is the source stage ID followed by `/forward`. The current geometry budget targets short stages. Larger terrain datasets need tiling or simplification.

| Input | Runtime use |
| --- | --- |
| `exports/road-and-buildings.json` | Timed length, identity, coordinate system, credits and a check of every timed center and road edge |
| `exports/stage-meshes.npz` | Terrain, indexed triangles, tree placements, station distances and 17-point gravel sections. The visible crowned road and collision share these sections, including both extensions. |
| `exports/rally-props.json` | Model names, position and orientation, including objects before zero and beyond the finish. Independent of the simulator's procedural model file with the same name. |
| `RallyKit/assets/catalog.json` | Lookup from original names to stable RallyKit IDs |
| `exports/pace-note-drafts.json` | Forward cues, excluding timing controls |

The MRS1 format uses little-endian values. A four-byte magic and a CRC32 of the remaining payload precede seven 32-bit counts (UTF-8 metadata bytes, terrain vertices, triangles, trees, road rows, start index and finish index). Metadata contains the route ID, display name, length, credits, splits, calls and prop poses. It is followed by terrain XYZ float triples, triangle index triples, tree XYZH float tuples and road XYZ float triples in row order. The loader reflects north and converts metres to centimetres. The converter has already transformed the separate object poses to east, south and up metres with Unreal yaw. Collision, tire surfaces and timing remain independent of scenery.

Preserve the external project's attribution and check the terms of all source data and models before sharing a generated pack.

## Verify

```powershell
python venue-importers/rally-stage/test_stage.py
python venue-importers/rally-stage/build.py ../rally-maps/Shag-Pond --check
.\platforms\windows\Test-Drive.ps1 -Tests rally_stage -RallyKit
.\platforms\windows\Test-Drive.ps1 -Tests rally_stage -StageLab
.\platforms\windows\Test-Drive.ps1 -Tests rally_stage -RallyKit -StagePreview
.\platforms\windows\Test-Drive.ps1 -Tests venues,rally,hill_climb
```

The synthetic converter tests need no external assets. The full driving test selects the first installed stage and drives it with normal steering, throttle and brake commands. Use a single installed stage to target Shag Pond. The optional preview run renders just the launch and opening metres. Other driving tests use an empty external stage directory.
