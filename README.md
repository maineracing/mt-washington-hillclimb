# Mt Washington Hillclimb

Drive the Mount Washington Auto Road from the Toll House to the summit in a timed hill climb. The simulator runs on Vehicle Lab, an Unreal Engine 5.8 project built with Chaos Vehicles. Tune the suspension and brakes in the garage, compare setups on the test pad or practice individual sectors of the climb.

**This is a source release.** It includes the simulator's C++ code, project settings, track data and standalone physics tests. Driving requires vehicle assets, materials and maps that are absent from this repository. There is no playable download here.

| Platform | Editor support | Packaged build |
| --- | --- | --- |
| [macOS](platforms/macos/README.md) | Editor module built on Apple silicon | Pending |
| [Windows x64](platforms/windows/README.md) | Experimental launcher, native build unverified | Planned |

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

1. Follow the platform link above to build `CarSimEditor`.
2. To drive, you need a matching local copy of `unreal/CarSim/Content/VehicleLab/`. The [asset inventory](content-manifest.json) lists file names and SHA-256 hashes. With Python 3 installed, run `python3 scripts/check_content.py` on macOS or `py -3 scripts\check_content.py` on Windows to check your copy.
3. Launch the garage or the hill climb. Drive with **W A S D** or the Xbox triggers and left stick. Press **1** to switch views and **F3** to rejoin the hill course.

Keep local saves, telemetry, editor output and binary assets out of commits. The Blender design bridge and full native release verification use additional inputs outside this source release.
