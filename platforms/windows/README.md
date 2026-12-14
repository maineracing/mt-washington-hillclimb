# Windows · Win64

## Play on Windows x64

[Download the standalone Windows game](https://github.com/maineracing/mt-washington-hillclimb/releases/download/v0.24.0/Mt-Washington-Hillclimb-0.24.0-Windows-x64.zip). Extract the entire ZIP, open the **Mt Washington Hillclimb** folder and run **CarSim.exe**. Keep the accompanying files and folders together. Press **F5** in the garage to start the climb. The game is experimental and runs without Unreal Editor or Visual Studio.

For a Logitech G920, press **F2** in the garage to [calibrate the wheel and pedals](#logitech-g920-wheel-and-pedals) and adjust force feedback.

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

## Logitech G920 wheel and pedals

The Windows game uses DirectInput for the wheel and pedals. G920 force feedback starts off for new profiles and profiles saved before force feedback was available.

1. Connect the pedals to the G920, plug in power and USB, and check that Windows sees the wheel in `joy.cpl`. Check the wheel and pedals in Logitech G HUB. Use separate throttle and brake axes.
2. Start `CarSim.exe` in the extracted folder. In the garage, press **F2** or click **Wheel & Pedals**. If the launcher took you to the hill, click **Garage** first.
3. Check that the steering device shows the G920. Click the device name to cycle controllers. Leave **Pedals** on **Connected to wheel** for the stock set. For a separate USB pedal unit, select it here. Click **Rescan devices** after changing connections.
4. Press and release all pedals once. Click **Calibrate**. Hold each requested position and click **Capture** with the mouse. Record center with feet off the pedals, full left, full right, then center again and press one pedal at a time. Capture the firmest comfortable brake press. Capture the clutch or choose **Skip**.
5. Check that steering centers at zero, reaches both ends, and the throttle and brake independently read 0% released and 100% pressed. Click **Bind** beside **Shift up** and pull the right paddle. Bind **Shift down** to the left paddle. Bind other wheel buttons as desired. Click **x** to clear a binding.
6. Click **Save & Enable**, release the accelerator, and choose **Dynamics Pad**. Test gentle turns, braking, both paddles and reverse before going to the mountain. **Q** selects reverse at rest. The brake remains a brake. In manual mode the optional clutch progressively cuts throttle. There is no simulated clutch engagement or H-pattern gearbox in this build.

**Center deadzone** and **Pedal deadzone** suppress idle movement. **Steering range** sets how much of the calibrated wheel travel reaches full steering. For example, 60% of a 900-degree calibration gives 540 degrees of usable travel. The physical wheel stops remain unchanged. Reduce **Full brake** to reach maximum braking with less pedal travel.

The game saves profiles per device pair in the game's `Saved/Wheel` directory. **Back** discards unsaved changes. **Use keyboard / pad** disables the wheel without deleting the calibration. A disconnected wheel releases its inputs. After reconnecting or switching back to the game, release the accelerator before pressing it again.

### G920 force feedback

1. Check the wheel is mounted securely. In the garage press **F2**. If the live inputs look right, keep your existing calibration. With the G920 selected, click **+** beside **Strength** once for **5%**. Leave **Direction** on **Normal**, then click **Save & Enable**.
2. Drive slowly on the **Dynamics Pad**. Keep hold of the rim and try a small turn each way. Check that the wheel gently pulls toward center while rolling. **End** on the keyboard stops game feedback and saves zero strength. If it pulls away from center, press **End**, stop the car, then return to **F2**, set 5%, switch **Direction** to **Inverted** and save before retesting.
3. Check that the force stops when stationary, back in the garage, or after switching away from the game. Release the accelerator before resuming. Increase strength gradually in 5% steps up to 100%. To disable feedback while keeping steering and pedals, choose **Off** in the feedback row and **Save & Enable**.

The three controls in **F2** work together. Click **Save & Enable** after changing them.

- **Strength** caps the combined feedback at 0–100% of the driver's range. Above 50% it also adds resistance in small and medium turns. **End** turns off all game forces.
- **Weight** increases resistance in ordinary turns without raising the output limit. **100%** retains the previous steering response. If the wheel still feels light, try **125%**, then **150%**. The maximum is **200%**. The wheel still lightens as the front tires lose grip.
- **Road feel** controls the pavement edge, bumps and rough ground. Start at **60%**. Try **80%** for stronger impacts, or **0%** for steering alone. Existing wheel profiles keep their strength and direction, with weight at 100% and road feel at 60%.

On the virtual hill course, cross the edge of the pavement at moderate speed. Look for a quick kick toward the tire that leaves the road, a continuing rumble on gravel or soil and a smaller opposite kick on the way back. Rear tires contribute a lighter pulse. Fast suspension compression and tire recontact can also produce a bump on pavement.

After a drive, open **F2** in the garage. **Peak sent** shows the highest force the game successfully requested from the driver since the panel was last closed, as a percentage of the full output range. The reading resets when you close the panel or switch devices. Actual torque at the rim depends on the wheel and its driver settings.

Steering weight increases with road speed and front tire load. Front slip and loose surfaces reduce centering. This is a steering feel model based on vehicle telemetry. Driver-side centering may still be present when game feedback is off.

Only the G920 steering X axis receives forces. The game requests exclusive foreground access to the wheel while driving with feedback enabled. If this fails, it falls back to input alone. Check the feedback row in **F2**, close other wheel apps, check G HUB and the wheel power supply, then save to retry.

## Automated driving tests

From PowerShell in the repository root, run the first command after building the editor module or the second after packaging.

```powershell
.\platforms\windows\Test-Drive.ps1
.\platforms\windows\Test-Drive.ps1 -Packaged
```

The garage test saves a custom setup, then launches a second process to load it and drive on the test pad. The other tests check the stock car's acceleration, braking and steering, simulated controller input, reverse, skidpad collision and a timed climb to the summit. The runner writes fresh JSON reports under `builds\tests\` and fails if the game exits unsuccessfully or a passing report is missing. To rerun a single test, add `-Tests hill_climb`.

Run `.\platforms\windows\Test-Drive.ps1 -Packaged -Tests wheel_input` to check DirectInput enumeration, simulated G920 calibration, legacy profiles, the strength range, steering weight and road feedback. The test checks each tire at 30, 60 and 120 Hz, drives the pad, then crosses the right shoulder of the hill course using the actual tire contacts. It uses temporary settings and simulated controls and never sends force to hardware. Verify motor direction and strength with the physical G920 using the steps above.

## Windows verification

Tested on December 13, 2026 with Unreal Engine 5.8.4, Visual Studio 2022 Build Tools 17.14.45, MSVC 14.44.35230, Windows SDK 10.0.26100.0 and a GeForce RTX 2060 SUPER.

The updated standalone Windows game passed all eight automated checks, including the G920 simulation and the climb to the summit. The steering, pedal calibration and force feedback were also tested on a physical Logitech G920.

The original v0.24.0 Shipping build passed its seven automated checks. The simulated driver covered 11,908 m from the Toll House to the summit with zero failures across 29,775 road collision probes. Separate checks confirmed the garage, chase and cockpit views rendered and the audio mixer produced engine sound at idle and under acceleration. The sound check used a temporary profile with background audio enabled.

Before marking Windows supported, test a physical gamepad and run the package on a PC without Unreal Editor installed.
