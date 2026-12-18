# Mt Washington Hillclimb

**[Play in Browser](https://mount-washington-hillclimb.maineracing.chatgpt.site/)** · [Contribute to the browser game](browser/README.md) · [All platforms](platforms/README.md) | [Race notebook and telemetry](vehicle-lab/README.md) | [Cars and experiments](experiments/README.md)

Drive the **Hill Climb Car** from the Toll House to the summit of Mount Washington. Race the clock on the Auto Road, practice individual sectors, or tune the suspension and brakes in the garage and compare setups on the test pad.

## Play or contribute in a browser

The [browser edition](browser/README.md) runs independently of the Unreal project. It includes the full timed climb, four practice sectors, keyboard, touch and standard gamepad controls, and a shared initials leaderboard. All client code, game assets, score API and browser tests live in [browser/](browser/).

With Node.js 24 or newer, run `node browser/serve.mjs` from the repository root and open [the local game](http://127.0.0.1:8148/). No package installation or release download is needed. The [contributor guide](browser/README.md) includes a sparse checkout for working on just that folder.

## Download and drive

| Download | What you get | How to start |
| --- | --- | --- |
| [Windows game · x64](https://github.com/maineracing/mt-washington-hillclimb/releases/download/v0.24.0/Mt-Washington-Hillclimb-0.24.0-Windows-x64.zip) | Standalone game. No editor required. | Extract the entire ZIP and run **CarSim.exe** inside **Mt Washington Hillclimb**. |
| [Mac app · Apple silicon](https://github.com/maineracing/mt-washington-hillclimb/releases/download/v0.24.0/Mt-Washington-Hillclimb-0.24.0-macOS-arm64.zip) | Standalone game. No editor required. | Extract the ZIP, read `Start Here.txt` and open **Mt Washington Hillclimb.app**. |
| [Complete Unreal project · Windows x64 and Mac](https://github.com/maineracing/mt-washington-hillclimb/releases/download/v0.24.0/Mt-Washington-Hillclimb-0.24.0-Unreal-5.8.zip) | C++ source, both maps and all 157 Unreal assets. Requires Unreal Engine 5.8 and a C++ toolchain. | Extract the ZIP. Follow the [Windows](platforms/windows/README.md) or [Mac](platforms/macos/README.md) guide. |

All three downloads include the mountain terrain, road, forest, scenery, custom car, driver, suspension hardware, test facility and materials. No Blender installation is needed. Use the named downloads above or visit [Releases for checksums](https://github.com/maineracing/mt-washington-hillclimb/releases/tag/v0.24.0). GitHub's **Code → Download ZIP** and automatic source archives omit the Unreal assets.

The Mac app is locally signed and unnotarized. macOS may block it. The Windows game is experimental and includes the Win64 fixes. To build it yourself, follow the [Windows guide](platforms/windows/README.md). The Unreal project ZIP supplies the assets, and the current `main` branch supplies the updated Windows source.

## First drive

From the garage, choose **Mount Washington**, then **Chase View** or **Cockpit**. You can also press **F5**. On some keyboards hold **Fn** for function keys.

In a build from this checkout, press **Enter** for the paved circuit or **F1** for **Mini Rally**. Both use the same 670 hp car as the hill climb. Select **Car / Lab** in the garage for adjustable engine torque and the original Lab handling. The Dynamics Pad always uses Lab settings.

### Included venues

The desktop base build from this checkout includes **Mount Washington, Circuit, Mini Rally, Dynamics Pad and both summer and winter Dirt Pad layouts**. All six Tracks choices are available offline. No separate venue repositories or add-on downloads are required to play them.

The [venue registry](unreal/CarSim/Content/Data/venues.json) and [shared route specification](docs/venues.md) live in this repo. The Unreal maps and other binary assets still come from the full project ZIP when building from source. Contributors can [validate the base catalog](scripts/Test-Venues.ps1) without downloading the maps.

### Optional Shag Pond rally stage

Install the [Shag Pond stage pack](venue-importers/rally-stage/README.md) from a separate rally-maps checkout with `python venue-importers/rally-stage/build.py ../rally-maps/Shag-Pond`. The desktop simulator loads packs from `~/MaineRacing/Stages/` on startup. Choose **Tracks → Next → Shag Pond → Drive** for the 1.605 km gravel shakedown. The optional RallyKit library adds the original controls, crews and signs. The six base choices remain playable without either import.

### Build a venue and place shared assets

From the repository root, run `node venue-builder/serve.mjs` and open the [local Venue Builder](http://127.0.0.1:8150/). The editor starts with Mini Rally's seven cone pairs. Place objects on Mini Rally, Circuit or Mount Washington, or register an additional baked hill map. Export the manifest to review changes before applying them. The three open pad selections remain in the base game.

- [RallyKit importer](venue-importers/rallykit/README.md) adds optional models from a separate rally-maps checkout. Run `node venue-importers/rallykit/import.mjs ../rally-maps` and reload the builder. RallyKit placements have a separate export.
- [Vehicle importer proposal](docs/vehicle-import.md) covers the rig, suspension, powertrain and test data needed for driveable cars.
- [Venue Builder guide](venue-builder/README.md) walks through placing a marker, exporting and testing in Unreal.
- [Shared assets](shared-assets/README.md) lists the rally signs, barriers, gates and people available in the builder and explains how to contribute a model.
- [Shared catalog](unreal/CarSim/Content/Data/shared-assets.json) supplies the asset IDs used by both the builder and the native game.

### Tracks and controls

Press **Esc** or click **Tracks** to pause and pick a venue. Use the arrow keys or D-pad to select a track, then **Enter** or **A** to drive. The picker keeps your current tires. To return to the same run, press **Esc** or **B**.

Click **Controls** or press **/** for the keyboard and gamepad guide. Use **Tab** or the bumpers to switch between Tracks, Controls, Setups, Presets and Help. On Windows, **F2** opens wheel calibration and button bindings. From the garage, a controller bumper focuses the top bar and **A** opens the highlighted item.

### Racing presets and brake bias

Open **Presets** in the garage or pause menu. Each factory preset starts from baseline with its own tires, spring rates, damping, travel, steering, brake bias, dirt balance and assists. **Apply** replaces unsaved tuning and restarts the current run. The selected car and all six save slots stay intact.

| Factory preset | When to use it |
| --- | --- |
| Circuit / Smooth Asphalt | Fast corners on pavement |
| Hill Climb / Rough Pavement | Uneven roads and crests |
| Gravel Rally / Tight Turns | Tight bends on Mini Rally |
| Snow & Ice / Stable | Winter pad practice with high assists |
| Dirt Drift / Easy Rotation | Practicing slides with traction control off |
| Rallycross / Jumps | Landing on the dirt pad with extra suspension travel |

Click **Setup Help** in the garage or open the **Help** tab while paused. Choose a symptom for adjustments to try. In the garage, select a setting by name to see a tip below the list. To compare setups, save the original, change one setting, then drive the same corner at the same speed.

Adjust **Brake bias F / R** in the garage in one percentage point steps. A 60 / 40 split sends 60% of pedal brake torque to the front before ABS. Moving bias forward helps resist rear lock. Moving it back can help turn-in. The two base brake settings set total capacity when a manual split is active. Click the split or step past 35% or 80% front to return to **Auto**, which uses the original brake settings and the race car's load-based adjustment. Old setups load in Auto. The handbrake always acts on the rear wheels only.

### Save and load car setups

Click **Browse Setups** in the garage or press **Insert** from the garage or a drive. Choose one of six slots with the mouse, arrows or D-pad. **K** or gamepad **X** saves the current car. Save again to confirm replacing an occupied slot. **L** or gamepad **A** loads the selected setup. Loading on track restarts the run. **Esc** or **B** closes the page.

On the **Setups** page, choose **Rename** (**N**), enter a name up to 30 characters and press **Enter**. Renaming changes only the saved label. **Use at Startup** (**S** or gamepad **Y**) loads the selected saved slot each time you launch. Select the marked slot and choose **Clear Startup** to return to the usual baseline. Saving over the startup slot also updates your next launch.

**Open Folder** shows your personal library. Windows stores it in `%LOCALAPPDATA%\CarSim\Saved\Setups`. Copy that folder to back up all six slots (`Setup_1.json` through `Setup_6.json`) and the optional startup preference (`Garage.json`). To share one setup, copy its file into an unused slot using that slot's filename. The editor can still read older project-local saves when the corresponding user slot is empty. Save again to put a copy in the personal folder. Factory presets are defined in `CarPresets.h`.

Each slot stores the car choice, suspension, mass and weight distribution, steering, tires, grip, dirt balance, brakes, Lab torque and driver aids. Older files without a car or dirt balance keep the current car and default to Sport dirt balance. Audio, wheel calibration and handbrake strength stay separate.

### Choose tires

In a local build, click **Racing**, **Street** or **Dirt** in the garage, or select **Tire type** and use the left and right arrows or D-pad. Press **K** to save the setup and **L** to reload it. Press **F6** when driving to check which tires are fitted.

| Tire | Pavement | Gravel and soil |
| --- | --- | --- |
| Racing | Highest grip and sharpest turn-in | Easiest to break traction |
| Street | More gradual steering response | More traction than Racing |
| Dirt | Softer response and longer braking distances | Best acceleration and braking grip |

Each wheel responds to the surface it touches. **Tire grip** scales the chosen set on all surfaces. Older setups and **Restore baseline** use Racing. The tire differences are simulation tuning estimates.

On pavement, listen for a soft scrub as you turn in. A wider slide brings out a higher squeal from the front tires and a lower one from the rear. Wheelspin raises the pitch. Under braking, listen for a rougher, lower sound as the wheels approach lockup. It fades as they roll again or the car stops.

To hear the difference, lower **Engine volume** in the garage and leave **Tire volume** at 100%. On the Dynamics Pad, brake in a straight line from 70 km/h with **ABS** on High, then repeat with it Off. Use **F6** to check the wheels.

### Dirt Pad

Press **3** for **Summer** or **4** for **Winter**, or choose either Dirt Pad in Tracks. Both share a 480 × 380 m layout. In summer, start on soil with orange cones and cross to the blue cones for gravel. Winter adds a 2 in (5.08 cm) layer of packed snow. The four puddles become ice patches with much lower grip. Try the **Snow & Ice** preset and compare braking across the same patches in both seasons.

Listen for low, uneven rumbling on dirt and sharp stone impacts on gravel. In winter, the snow crunch softens to a faint hiss over ice. Spin the tires to hear material scatter, then pull the handbrake to hear the rear tires scrape. Each wheel follows its own surface, so you can hear both sides of a crossing.

Press **5** or click **Jump** on either pad to line up with the ramp. Accelerate straight through the orange gates. Try approaching the 2.4 m crest at 85–90 km/h with the **Rallycross** preset. The HUD shows time with all four wheels off the ground and keeps the longest flight until reset. Press **5** to repeat or **R** for the main starting gate.

Each half has two 45 m radius circles for figure eights, a line of slalom cones 20 m apart near the middle and a braking lane marked every 50 m near the outer edge. Cones can slide, tumble and collide with one another. **R** resets the car and stands the cones back up. Crossing the outer runoff also resets the car.

Each tire leaves a track on soil, gravel and packed snow. Wheelspin, braking and sideways slides throw up extra dirt or powder and leave stronger prints. Use the overhead camera (**C** or gamepad **Y** to cycle views) to see where each axle went. Tracks fade or get replaced as you drive, and reset clears them. They are visual marks and do not change the surface grip.

Follow the yellow circle on the far side of the soil area for a 38 m radius banked turn. The slope reaches about 15° along the dashed line. Compare it with the flat figure eights. The map shows summer puddles in blue and winter ice in white. Turn slightly right after the starting gate for the nearest one. Each tire loses grip and throws spray as it crosses the water in summer.

Fit **Dirt** tires and compare **Dirt balance** in the garage. **Stable** resists slides, **Sport** is the default, and **Loose** sends more drive to the rear. These settings apply to the Dirt Pad and Mini Rally. Try holding the same speed and steering angle on a circle. The bars show the average slip angle at each axle. Use **F6** for individual wheels.

With **Dirt** tires and **Sport** or **Loose**, the rear steps out more readily under the handbrake. With **ABS Off**, firm pedal braking can also bring the rear around as the rear wheels slow relative to the ground. Try the same bend at 50 km/h while coasting, then with a brief handbrake pull, then with a firm pedal press. Release the brake and unwind the steering to let the tires recover.

On the **Winter Dirt Pad**, a stopped rear wheel slides more freely across the snow. Watch for **REAR LOCK** and release the lever before the car reaches the heading you want. The rear can keep coming around as the tires spin back up. See the [Firm handbrake comparison](docs/loose-braking.md#firm-handbrake-on-packed-snow).

### Mini Rally

Fit **Dirt** in the garage and press **F1**. On a tight bend, ease off the throttle, turn in, briefly hold **Space** or **A** on an Xbox controller, then release and unwind the steering as you accelerate. For a wheel, use **F2 → Wheel buttons → Handbrake → Bind** in the garage and save the profile. The handbrake is a hold control.

For a first run, leave **Tire grip** at **1.00x** and traction control at **Auto**. Try easing off as you turn, then feed in power to move the rear out. The handbrake disconnects rear drive and brakes only the rear wheels. Hold it to keep them locked. Rear drive returns progressively on release. Above 8 km/h the rally and Dirt Pad display changes from **HANDBRAKE** to **REAR LOCK** when both rear wheels stop turning.

For less rotation, press **/** and set **Rally and Dirt Pad handbrake** to **Gentle**. Use the left and right arrows or D-pad to choose **Gentle**, **Normal** or **Firm**. This preference takes effect on resume and persists across sessions. On release, each rear tire takes time to spin back up. Expect a longer slide on snow. For a repeatable test, try the same turn at 50 km/h with a brief pull, then repeat it with a longer hold.

The chase camera follows part of the slide so you can see the corner exit. The arrow previews a bend ahead and shows the approximate distance to it. Move the mouse to the top edge or use a controller bumper to bring back the driving menu.

The forest loop starts on gravel. Try the same line twice over the opening ripples, then cross the ruts in the darker dirt bends. Loaded, sliding wheels deepen the grooves and push loose material to either side. The softer soil wears faster. **F6** shows wheel load, travel and slip. Use Pro telemetry’s **Road** tab to compare grip and wear by distance.

Select **Mini Rally** in **Esc → Tracks** and click **Road Wear** or press **W** or controller **X**. Leave it on to sweep loose gravel out of the wheel paths and pile it up on either side as you drive. Turn it off to compare car setups on the original, fixed road. The game remembers the setting. Use **Resume** after switching it back on to recover the wear from your current session.

Try driving to one side of the initial grooves, then press **R**. Your darker tire tracks stay visible on the next run. Sliding widens the marks and repeated passes darken them. **F3** rejoins nearby and preserves the tracks and ruts. **F1** selects Mini Rally again and restores the original surface. The verges have more room with the tape and roadside posts removed. Trees, boulders and the start gate supports are solid. Cones can still move. See [Mini Rally surface and collision tests](docs/mini-rally-road.md).

Use **F3** or D-pad Up to rejoin nearby, **R** to restart at the checkered gate and **F4** to show your best clean lap. The paved and rally courses keep separate ghosts for each car.

| Action | Control |
| --- | --- |
| Accelerate, brake, steer | **W**, **S**, **A / D** or Xbox triggers and left stick |
| Change camera | **1** |
| Rejoin the road | **F3** |
| Select a practice sector at the start | **F4** |

The Hill Climb Car is a custom simulation model. See [credits and data sources](CREDITS.md) and [packaged game terms](Runtime-terms.txt).

## Review a drive

Click **Telemetry** in the top bar or press **Esc → Telemetry**. The game pauses and opens your current session in a local browser report. Move the mouse to the top while driving to reveal the bar. On a controller use **LB/RB** on the driving screen and **A** to select. **Page Down** opens the same report.

The desktop game records a **20 Hz** driving log automatically. For high-speed suspension or braking work, press **/**, click **20 Hz / PRO** in Controls until it reads **PRO 120 Hz**, then resume. **Page Up** marks a moment while driving. **Log Folder** opens the recordings.

Try **Braking** to see which wheels locked, then **Driver** to check the yaw response. Pick a second run in **B**, align by the first marker, brake application or landing and drag across the plots to zoom. See the [telemetry guide](docs/telemetry.md) for channels, timing, older logs and repeatable tests.

## Run the physics tests

You can run these checks without Unreal Engine or game content. They exercise torque distribution, tire effects and audio, wheel contact over steps and slopes, suspension support during rebound, Mini Rally road lookup, persistent tire marks and telemetry write recovery. Use a C++17 compiler with assertions enabled.

**macOS** · From the repository root in Terminal

```sh
mkdir -p builds/tests
clang++ -std=c++17 scripts/test_hill_differential.cpp -o builds/tests/differential
./builds/tests/differential
clang++ -std=c++17 scripts/test_tire_response.cpp -o builds/tests/tires
./builds/tests/tires
clang++ -std=c++17 scripts/test_tire_audio.cpp -o builds/tests/tire_audio
./builds/tests/tire_audio
clang++ -std=c++17 scripts/test_tire_contact.cpp -o builds/tests/contact
./builds/tests/contact
clang++ -std=c++17 scripts/test_rally_prints.cpp -o builds/tests/prints
./builds/tests/prints
clang++ -std=c++17 scripts/test_rally_grid.cpp -o builds/tests/rally_grid
./builds/tests/rally_grid
clang++ -std=c++17 scripts/test_log_buffer.cpp -o builds/tests/log_buffer
./builds/tests/log_buffer
```

**Windows** · From the repository root in an x64 Native Tools Command Prompt for Visual Studio

```bat
if not exist builds\tests mkdir builds\tests
cl /nologo /EHsc /std:c++17 scripts\test_hill_differential.cpp /Fobuilds\tests\differential.obj /Febuilds\tests\differential.exe
builds\tests\differential.exe
cl /nologo /EHsc /std:c++17 scripts\test_tire_response.cpp /Fobuilds\tests\tires.obj /Febuilds\tests\tires.exe
builds\tests\tires.exe
cl /nologo /EHsc /std:c++17 scripts\test_tire_audio.cpp /Fobuilds\tests\tire_audio.obj /Febuilds\tests\tire_audio.exe
builds\tests\tire_audio.exe
cl /nologo /EHsc /std:c++17 scripts\test_tire_contact.cpp /Fobuilds\tests\contact.obj /Febuilds\tests\contact.exe
builds\tests\contact.exe
cl /nologo /EHsc /std:c++17 scripts\test_rally_prints.cpp /Fobuilds\tests\prints.obj /Febuilds\tests\prints.exe
builds\tests\prints.exe
cl /nologo /EHsc /std:c++17 scripts\test_rally_grid.cpp /Fobuilds\tests\rally_grid.obj /Febuilds\tests\rally_grid.exe
builds\tests\rally_grid.exe
cl /nologo /EHsc /std:c++17 scripts\test_log_buffer.cpp /Fobuilds\tests\log_buffer.obj /Febuilds\tests\log_buffer.exe
builds\tests\log_buffer.exe
```

Each test exits with status zero on success. The [source checks](.github/workflows/source-checks.yml) run on macOS and Windows. They do not build Unreal or test gameplay.

For the [packaged physics benchmarks](benchmarks/README.md), run `.\platforms\windows\Test-Drive.ps1 -Packaged -Tests physics` from PowerShell. The guide includes the original and current suspension measurements, skidpad results, tire audio checks and known failures. Raw recordings stay in `builds/tests/`.

The [Performance Lab](benchmarks/performance-lab.md) measures rendered frame times, CPU and GPU work, vehicle physics, memory and loading in five scenarios. With a current Windows editor build and Morton Cutoff installed, run `python -B scripts/performance_lab.py`. Use `--scenarios garage surface hill rally` for the built-in venues.

For the [670 HP automated driving suite](benchmarks/driving-suite.md), run `python -B scripts/driving_suite.py --package builds/windows-landing --workers 3` with a current Win64 package. It drives eight maneuvers both ways, repeats each condition three times and generates an offline HTML report from 120 Hz telemetry. See the [landing recovery study](benchmarks/landing-recovery.md) for the updated suspension reference. Run `python -B scripts/test_driving_suite.py` for the source-only checks.

For an Unreal recording, launch the rebuilt editor in game mode with `-CarTest=grip_brake -UseFixedTimeStep -FPS=120 -DeterministicAudio -AllowAudio -ExecCmds="au.nrt.RenderEveryTick 0,au.NeverMuteNonRealtimeAudioDevices 1" -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0`. Check `Saved/Tests/grip_brake_abs.wav` and `grip_brake_lock.wav` for the same stop with High ABS and with ABS Off. The report compares slip, tire level during braking, fade as speed falls and silence at rest. Use `grip_front` or `grip_rear` for a progressive cornering slide on one axle.

Use `-CarTest=grip_loose` with the same audio flags to compare gravel, dirt and packed snow at 14 m/s. Each four-second recording starts with straight rolling, adds a sideways slide, then locks the rear wheels. Compare `grip_loose_gravel.wav`, `grip_loose_dirt.wav` and `grip_loose_snow.wav` at the same playback volume.

## Work on the simulator

Both platforms use [CarSim.uproject](unreal/CarSim/CarSim.uproject) and the [same runtime module](unreal/CarSim/Source/CarSim). See [vehicle movement](unreal/CarSim/Source/CarSim/CarMovement.cpp), [hill-climb timing](unreal/CarSim/Source/CarSim/CarHillClimb.cpp) and the [baseline assumptions](configs/parameter_provenance.json).

### Compare wheel contact

The Unreal car samples a [circular tread](unreal/CarSim/Source/CarSim/TireContact.h) ahead of and behind each wheel. A center hit is still required. The suspension can unload during rebound without pulling the chassis toward the ground. The model assumes rigid tires and has no separate vertical wheel bodies.

The Lab car keeps the garage damping setting for slow suspension motion. Above 0.12 m/s of **damper speed**, compression force builds more slowly, especially at the rear. The front dampers resist initial rebound more strongly to limit body rise, then ease that resistance earlier as the springs unload. This helps the wheels follow the road after a crest. The rear rebound relief speed stays at 0.50 m/s. The [curve parameters](configs/parameter_provenance.json) are estimates. The hill car retains its own compliant suspension.

For a controlled comparison, run `-CarTest=bump -UseFixedTimeStep -FPS=120` in fresh user directories. Add one of these test-only switches per repeat. The default Lab run records `conditions.damper_model` as `lab_rebound_relief_v3`, with separate front and rear extension slopes. The earlier models retain their original conditions.

| Switch | Lab suspension and contact |
|---|---|
| `-CarDamperV2` | Previous load-dependent front relief with the same initial rebound slope on both axles |
| `-CarFixedRelief` | Previous rebound relief at 0.50 m/s on both axles with rolling tread |
| `-CarLinearRide` | Previous linear damper with the rebound limit and rolling tread |
| `-CarPointContact` | Linear damper with the rebound limit and single-point contact |
| `-CarLegacyContact` | Original linear damper and single-point contact |

For rate sensitivity use `-CarTest=step_bump` or `-CarTest=step_smooth` with `-CarStudyHz=120`, `240` and `480`. Keep the same setup, course and measurement window. Compare body heave, pitch, vertical acceleration, missed contacts and the time each wheel carries less than 1 N, including samples where the center ray still hits the road.

#### Future test — 25 mm smooth bump

- [ ] Reduce the local peak in vertical body acceleration toward the v2 result while preserving the v3 gains in body movement, tire contact and sharp-bump response.

On 14 December 2026, the Lab car crossed the 25 mm smooth bump at 30 km/h with Racing tires and Sport balance. At 120 Hz, peak vertical acceleration at the center of mass (10 Hz filter) rose from **3.39 to 3.45 m/s²** even as peak heave fell from **1.31 to 1.26 cm** (v2 `E60F9E0A` → v3 `F33A1C47`). Measure this bump separately because the peak over the full smooth lane fell.

Compare any change against v3 under the same conditions. Check heave and pitch on both lanes, minimum front tire load on the 50 mm smooth bump (507 N per tire at 120 Hz), missed contacts, time below 1 N and peak acceleration on sharp bumps. Rerun the same 39 Unreal tests and eight additional checks per build, including three repeats per lane at 120, 240 and 480 Hz, mesh density and entry timing variations, skidpad runs and hill climbs. Keep the original 42–83 m window for lane comparisons and report source checks separately.

### Build from a checkout

For a Git checkout, copy `unreal/CarSim/Content/VehicleLab/` and `Mapping/` from the matching full project ZIP to the same paths in your clone. Keep the asset filenames intact so Unreal can resolve references. Use the checkout's source and launchers when testing changes made after the release.

Verify the original [v0.24.0 inventory](content-manifest.json) before editing with
`python3 -B scripts/check_content.py --profile release` on macOS or
`py -3 -B scripts/check_content.py --profile release` on Windows.
The default check also recognizes complete [scenery updates](content-updates.json).
For the enhanced build, require all 210 files with `--profile full`.
The manifests contain SHA-256 fingerprints. They do not supply the assets.

- **Summer terrain.** Run [summer_terrain.py](unreal/CarSim/Content/Python/summer_terrain.py)
  via Unreal Editor 5.8 Tools → Execute Python Script. It replaces M_Region,
  M_Highlands and M_Horizon using the installed hill textures.
- **Mini Rally.** Run `node scripts/rally_gravel.mjs` at the repository root and
  execute [build_rally_material.py](scripts/build_rally_material.py) in the editor.
  It creates the rally material and two textures in VehicleLab/MiniRally.
- **Forest.** Install the complete 50-file local asset set in
  `unreal/CarSim/Content/Pond` for Mini Rally, Morton Cutoff and Shag Pond.
  Both content folders are on the cook list. See the [authoring guide](experiments/README.md#optional-forest-content-authoring).

Rebuild the package after installing assets. Regenerating or resaving Unreal
assets can change their bytes. Investigate any mismatch before updating hashes.
For an exact match on another machine, use the same approved local editor
assets and preserve directory names. Keep import metadata out of releases.

Keep local saves, telemetry, editor output and unreviewed binary assets out of commits. The separate Blender design bridge and original modeling files are outside the scope of the simulator downloads.
