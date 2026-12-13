# Windows · Win64

**Experimental.** The launcher targets the UE 5.8 editor. A Windows build and a drive on Windows still need verification. No installer or packaged game is included.

## Build the editor module

Install Unreal Engine 5.8 and a [compatible Visual Studio C++ toolchain](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine). For Visual Studio 2022, use 17.14 or newer with **Game development with C++** and a Windows SDK.

Open Command Prompt in the repository root. The launcher checks `%ProgramFiles%\Epic Games\UE_5.8` by default. For a custom installation, set the folder that contains `Engine`, for example `set "UE_ENGINE_ROOT=D:\Epic Games\UE_5.8"`.

```bat
platforms\windows\VehicleLab.cmd build
```

This builds the shared `CarSimEditor` target in the Development configuration. You can also generate Visual Studio project files from `unreal\CarSim\CarSim.uproject`.

## Drive with local content

The public source tree omits the Unreal assets. If you have the matching content, copy the entire `VehicleLab` folder into `unreal\CarSim\Content\`. The test pad should be at `unreal\CarSim\Content\VehicleLab\Maps\TestPad.umap`. Keep the original folder names. Use either command to launch.

```bat
platforms\windows\VehicleLab.cmd garage
platforms\windows\VehicleLab.cmd hill
```

## Before marking Windows supported

- Build from a clean checkout. Check steering, throttle, brakes, reverse, gamepad input and audio on the test pad.
- Start a climb, change cameras, cross a timing gate, restart and verify that a setup survives relaunch.
- Package to `builds/windows/`. Check the cooked maps, vehicle, materials and `Content/Data` JSON files on a PC without the editor. Record the engine, toolchain and GPU used.
- After distribution review, attach the complete tested package as `VehicleLab-<version>-Windows-x64.zip` to the same release as macOS.
