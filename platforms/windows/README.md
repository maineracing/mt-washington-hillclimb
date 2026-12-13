# Windows · Win64

## Play on Windows x64

[Download the standalone Windows game](https://github.com/maineracing/mt-washington-hillclimb/releases/download/v0.24.0/Mt-Washington-Hillclimb-0.24.0-Windows-x64.zip). Extract the entire ZIP, open the **Mt Washington Hillclimb** folder and run **CarSim.exe**. Keep the accompanying files and folders together. Press **F5** in the garage to start the climb. The game is experimental and runs without Unreal Editor or Visual Studio.

## Build from source

Use the current `main` branch for the Windows fixes and the v0.24.0 project ZIP for the assets.

1. Clone this revision to a short path such as `C:\Games\Hillclimb`. Download the **Unreal-5.8** ZIP from [the release](https://github.com/maineracing/mt-washington-hillclimb/releases/tag/v0.24.0). Copy only `unreal\CarSim\Content\VehicleLab\` and `Mapping\` from inside the ZIP's top folder to the same paths in your checkout. The ZIP's source predates the Windows fixes.
2. Install the engine and tools below.
3. Double-click **Drive Mount Washington.cmd** in the checkout. The launcher builds the missing editor module on first use, then starts the climb.

## Build the editor module

Install Unreal Engine 5.8 and a [compatible Visual Studio C++ toolchain](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine). For Visual Studio 2022, use 17.14 or newer with **Game development with C++** and a Windows SDK.

Open Command Prompt in the repository root. The launcher checks `%ProgramFiles%\Epic Games\UE_5.8` by default. For a custom installation, set the folder that contains `Engine`, for example `set "UE_ENGINE_ROOT=D:\Epic Games\UE_5.8"`.

```bat
platforms\windows\VehicleLab.cmd build
```

This builds the shared `CarSimEditor` target in the Development configuration. You can also generate Visual Studio project files from `unreal\CarSim\CarSim.uproject`.

## Launch or package

From the repository root, run one of these commands to open the garage or drive the hill. For custom installations use the same Command Prompt where you set `UE_ENGINE_ROOT`.

```bat
platforms\windows\VehicleLab.cmd garage
platforms\windows\VehicleLab.cmd hill
```

If the development launcher reports missing content, check that `unreal\CarSim\Content\VehicleLab\Maps\TestPad.umap` exists. GitHub's automatic source ZIP omits the game assets.

To build the standalone Win64 Shipping game, run `platforms\windows\VehicleLab.cmd package`. Keep the entire `builds\windows\` folder together, including the credits, runtime terms and mapping data. Start the game with `CarSim.exe`.

## Automated driving tests

From PowerShell in the repository root, run the first command after building the editor module or the second after packaging.

```powershell
.\platforms\windows\Test-Drive.ps1
.\platforms\windows\Test-Drive.ps1 -Packaged
```

The garage test saves a custom setup, then launches a second process to load it and drive on the test pad. The other tests check the stock car's acceleration, braking and steering, simulated controller input, reverse, skidpad collision and a timed climb to the summit. The runner writes fresh JSON reports under `builds\tests\` and fails if the game exits unsuccessfully or a passing report is missing. To rerun a single test, add `-Tests hill_climb`.

These checks run without graphics or sound. Verify rendering, audio and a physical gamepad separately.

## Windows verification

Tested on December 13, 2026 with Unreal Engine 5.8.4, Visual Studio 2022 Build Tools 17.14.45, MSVC 14.44.35230, Windows SDK 10.0.26100.0 and a GeForce RTX 2060 SUPER.

The Shipping build passed all seven automated checks. The simulated driver covered 11,908 m from the Toll House to the summit with zero failures across 29,775 road collision probes. Separate checks confirmed the garage, chase and cockpit views rendered and the audio mixer produced engine sound at idle and under acceleration. The sound check used a temporary profile with background audio enabled.

Before marking Windows supported, test a physical gamepad and run the package on a PC without Unreal Editor installed.
