# Mt Washington Hillclimb

**[Play in Browser](https://mount-washington-hillclimb.maineracing.chatgpt.site/)** · [Contribute to the browser game](browser/README.md) · [All platforms](platforms/README.md) | [Race notebook and telemetry](vehicle-lab/README.md)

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

### Dirt Pad

Press **3** for **Summer** or **4** for **Winter**, or choose either Dirt Pad in Tracks. Both share a 480 × 380 m layout. In summer, start on soil with orange cones and cross to the blue cones for gravel. Winter adds a 2 in (5.08 cm) layer of packed snow. The four puddles become ice patches with much lower grip. Try the **Snow & Ice** preset and compare braking across the same patches in both seasons.

Press **5** or click **Jump** on either pad to line up with the ramp. Accelerate straight through the orange gates. Try approaching the 2.4 m crest at 85–90 km/h with the **Rallycross** preset. The HUD shows time with all four wheels off the ground and keeps the longest flight until reset. Press **5** to repeat or **R** for the main starting gate.

Each half has two 45 m radius circles for figure eights, a line of slalom cones 20 m apart near the middle and a braking lane marked every 50 m near the outer edge. Cones can slide, tumble and collide with one another. **R** resets the car and stands the cones back up. Crossing the outer runoff also resets the car.

Each tire leaves a track on soil, gravel and packed snow. Wheelspin, braking and sideways slides throw up extra dirt or powder and leave stronger prints. Use the overhead camera (**C** or gamepad **Y** to cycle views) to see where each axle went. Tracks fade or get replaced as you drive, and reset clears them. They are visual marks and do not change the surface grip.

Follow the yellow circle on the far side of the soil area for a 38 m radius banked turn. The slope reaches about 15° along the dashed line. Compare it with the flat figure eights. The map shows summer puddles in blue and winter ice in white. Turn slightly right after the starting gate for the nearest one. Each tire loses grip and throws spray as it crosses the water in summer.

Fit **Dirt** tires and compare **Dirt balance** in the garage. **Stable** retains the previous calibration, **Sport** is the new default, and **Loose** sends more drive to the rear. These settings apply to the Dirt Pad and Mini Rally. Try holding the same speed and steering angle on a circle. The bars show the average slip angle at each axle. Use **F6** for individual wheels.

### Mini Rally

Fit **Dirt** in the garage and press **F1**. On a tight bend, ease off the throttle, turn in, briefly hold **Space** or **A** on an Xbox controller, then release and unwind the steering as you accelerate. For a wheel, use **F2 → Wheel buttons → Handbrake → Bind** in the garage and save the profile. The handbrake is a hold control.

For a first run, leave **Tire grip** at **1.00x** and traction control at **Auto**. Try easing off as you turn, then feed in power to move the rear out. The handbrake disconnects rear drive and brakes only the rear wheels. Hold it to keep them locked. Rear drive returns progressively on release. Above 8 km/h the rally and Dirt Pad display changes from **HANDBRAKE** to **REAR LOCK** when both rear wheels stop turning.

For less rotation, press **/** and set **Rally and Dirt Pad handbrake** to **Gentle**. Use the left and right arrows or D-pad to choose **Gentle**, **Normal** or **Firm**. This preference takes effect on resume and persists across sessions. On release, each rear tire takes time to spin back up. Expect a longer slide on snow. For a repeatable test, try the same turn at 50 km/h with a brief pull, then repeat it with a longer hold.

The chase camera follows part of the slide so you can see the corner exit. The arrow previews a bend ahead and shows the approximate distance to it. Move the mouse to the top edge or use a controller bumper to bring back the driving menu.

The forest loop starts on gravel. Drive over the ripples on the first straight to compare suspension settings, then try braking and accelerating through the darker dirt bends. The route display marks the dirt section in amber and shows the surface under the tires. Press **F6** to see each wheel’s load, travel and slip.

Use **F3** or D-pad Up to rejoin nearby, **R** to restart at the checkered gate and **F4** to show your best clean lap. The paved and rally courses keep separate ghosts for each car.

| Action | Control |
| --- | --- |
| Accelerate, brake, steer | **W**, **S**, **A / D** or Xbox triggers and left stick |
| Change camera | **1** |
| Rejoin the road | **F3** |
| Select a practice sector at the start | **F4** |

The Hill Climb Car is a custom simulation model. See [credits and data sources](CREDITS.md) and [packaged game terms](Runtime-terms.txt).

## Run the physics tests

You can run both checks without Unreal Engine or game content. They exercise torque distribution across the wheels and the tire response to braking, cornering and wheelspin. Use a C++17 compiler with assertions enabled.

**macOS** · From the repository root in Terminal

```sh
mkdir -p builds/tests
clang++ -std=c++17 scripts/test_hill_differential.cpp -o builds/tests/differential
./builds/tests/differential
clang++ -std=c++17 scripts/test_tire_response.cpp -o builds/tests/tires
./builds/tests/tires
```

**Windows** · From the repository root in an x64 Native Tools Command Prompt for Visual Studio

```bat
if not exist builds\tests mkdir builds\tests
cl /nologo /EHsc /std:c++17 scripts\test_hill_differential.cpp /Fobuilds\tests\differential.obj /Febuilds\tests\differential.exe
builds\tests\differential.exe
cl /nologo /EHsc /std:c++17 scripts\test_tire_response.cpp /Fobuilds\tests\tires.obj /Febuilds\tests\tires.exe
builds\tests\tires.exe
```

Each test exits silently with status zero on success. The [source checks](.github/workflows/source-checks.yml) run on macOS and Windows. They do not build Unreal or test gameplay.

## Work on the simulator

Both platforms use [CarSim.uproject](unreal/CarSim/CarSim.uproject) and the [same runtime module](unreal/CarSim/Source/CarSim). See [vehicle movement](unreal/CarSim/Source/CarSim/CarMovement.cpp), [hill-climb timing](unreal/CarSim/Source/CarSim/CarHillClimb.cpp) and the [baseline assumptions](configs/parameter_provenance.json).

For a Git checkout, copy `unreal/CarSim/Content/VehicleLab/` and `Mapping/` from the matching full project ZIP to the same paths in your clone. Keep the asset filenames intact so Unreal can resolve references. Use the checkout's source and launchers when testing changes made after the release.

To verify the [asset inventory](content-manifest.json) before editing, run `python3 scripts/check_content.py` on macOS or `py -3 scripts\check_content.py` on Windows with Python 3 installed. The script checks each asset against its SHA-256 digest.

To apply the summer scenery update to the v0.24.0 project, verify the assets first. Open the project in Unreal Editor 5.8 and choose **Tools → Execute Python Script**. Select [summer_terrain.py](unreal/CarSim/Content/Python/summer_terrain.py) from this checkout. It saves new versions of `M_Region`, `M_Highlands` and `M_Horizon`, so those three hashes will differ from the release inventory afterward. Rebuild packaged games to include the update.

Keep local saves, telemetry, editor output and unreviewed binary assets out of commits. The separate Blender design bridge and original modeling files are outside the scope of the simulator downloads.
