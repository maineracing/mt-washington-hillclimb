# Windows · Win64

**Experimental.** Windows requires a local build. A native Unreal build and a drive on Windows still need verification.

1. Download the **Unreal-5.8** ZIP from [the release](https://github.com/maineracing/mt-washington-hillclimb/releases/tag/v0.24.0). Extract it to a short path such as `C:\Games\Hillclimb`. This ZIP includes all game content.
2. Install the engine and tools below.
3. Double-click **Drive Mount Washington.cmd** in the extracted folder. The launcher builds the missing editor module on first use, then starts the climb.

## Build the editor module

Install Unreal Engine 5.8 and a [compatible Visual Studio C++ toolchain](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine). For Visual Studio 2022, use 17.14 or newer with **Game development with C++** and a Windows SDK.

Open Command Prompt in the repository root. The launcher checks `%ProgramFiles%\Epic Games\UE_5.8` by default. For a custom installation, set the folder that contains `Engine`, for example `set "UE_ENGINE_ROOT=D:\Epic Games\UE_5.8"`.

```bat
platforms\windows\VehicleLab.cmd build
```

This builds the shared `CarSimEditor` target in the Development configuration. You can also generate Visual Studio project files from `unreal\CarSim\CarSim.uproject`.

## Launch or package

From the extracted project root, run one of these commands to open the garage or drive the hill. For custom installations use the same Command Prompt where you set `UE_ENGINE_ROOT`.

```bat
platforms\windows\VehicleLab.cmd garage
platforms\windows\VehicleLab.cmd hill
```

If the launcher reports missing content, check that `unreal\CarSim\Content\VehicleLab\Maps\TestPad.umap` exists. GitHub's automatic source ZIP omits the game assets.

To attempt a standalone Win64 build, run `platforms\windows\VehicleLab.cmd package`. The output goes in `builds\windows\`.

## Before marking Windows supported

- Build from a clean checkout. Check steering, throttle, brakes, reverse, gamepad input and audio on the test pad.
- Start a climb, change cameras, cross a timing gate, restart and verify that a setup survives relaunch.
- Package to `builds/windows/`. Check the cooked maps, vehicle, materials and `Content/Data` JSON files on a PC without the editor. Record the engine, toolchain and GPU used.
- Include credits, runtime terms and mapping data with the tested Windows package.
