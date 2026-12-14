# Mt Washington Hillclimb

**[Play in Browser](https://mount-washington-hillclimb.maineracing.chatgpt.site/)** · [Contribute to the browser game](browser/README.md) · [All platforms](platforms/README.md)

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
