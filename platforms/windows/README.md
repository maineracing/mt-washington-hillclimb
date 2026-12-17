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
2. Start `CarSim.exe` in the extracted folder. Press **F2** in the garage or on track to open **Wheel & Pedals**. During a drive, the game pauses until you return to **Controls** and choose **Resume**.
3. Check that the steering device shows the G920. Click the device name to cycle controllers. Leave **Pedals** on **Connected to wheel** for the stock set. For a separate USB pedal unit, select it here. Click **Rescan devices** after changing connections.
4. Press and release all pedals once. Click **Calibrate**. Hold each requested position and click **Capture** with the mouse. Record center with feet off the pedals, full left, full right, then center again and press one pedal at a time. Capture the firmest comfortable brake press. Capture the clutch or choose **Skip**.
5. Check that steering centers at zero, reaches both ends, and the throttle and brake independently read 0% released and 100% pressed. Click **Bind** beside **Shift up** and pull the right paddle. Bind **Shift down** to the left paddle. Bind **Handbrake** to a spare wheel button. Hold it to apply the lever and release to restore rear drive in Mini Rally. Click **x** to clear a binding.
6. Click **Save & Enable**, release the accelerator, and choose **Dynamics Pad**. Test gentle turns, braking, both paddles and reverse before going to the mountain. **Q** selects reverse at rest. The brake remains a brake. In manual mode the optional clutch progressively cuts throttle. There is no simulated clutch engagement or H-pattern gearbox in this build.

**Center deadzone** and **Pedal deadzone** suppress idle movement. **Steering range** sets how much of the calibrated wheel travel reaches full steering. For example, 60% of a 900-degree calibration gives 540 degrees of usable travel. The physical wheel stops remain unchanged. Reduce **Full brake** to reach maximum braking with less pedal travel.

The game saves profiles per device pair in the game's `Saved/Wheel` directory. **Back** discards unsaved changes. **Use keyboard / pad** disables the wheel without deleting the calibration. A disconnected wheel releases its inputs. After reconnecting or switching back to the game, release the accelerator before pressing it again.

### G920 force feedback

1. Check the wheel is mounted securely. In the garage press **F2**. If the live inputs look right, keep your existing calibration. With the G920 selected, click **+** beside **Strength** once for **5%**. Leave **Direction** on **Normal**, then click **Save & Enable**.
2. Drive slowly on the **Dynamics Pad**. Keep hold of the rim and try a small turn each way. Check that the wheel gently pulls toward center while rolling. **End** on the keyboard stops game feedback and saves zero strength. If it pulls away from center, press **End**, stop the car, then return to **F2**, set 5%, switch **Direction** to **Inverted** and save before retesting.
3. Check that the force stops when stationary, back in the garage, or after switching away from the game. Release the accelerator before resuming. Increase strength gradually in 5% steps up to 100%. To disable feedback while keeping steering and pedals, choose **Off** in the feedback row and **Save & Enable**.

If DirectInput loses control of the wheel during a force update, the game drops
that update and reconnects when the game has focus and fresh wheel input.
Release the accelerator to rearm. For a motor error, check the driver and use
**Save & Enable** to retry.

The three controls in **F2** work together. Click **Save & Enable** after changing them.

- **Strength** caps the combined feedback at 0–100% of the driver's range. Above 50% it also adds resistance in small and medium turns. **End** turns off all game forces.
- **Weight** increases resistance in ordinary turns without raising the output limit. **100%** retains the previous steering response. If the wheel still feels light, try **125%**, then **150%**. The maximum is **200%**. The wheel still lightens as the front tires lose grip.
- **Road feel** controls the pavement edge, bumps and rough ground. Start at **60%**. Try **80%** for stronger impacts, or **0%** for steering alone. Existing wheel profiles keep their strength and direction, with weight at 100% and road feel at 60%.

On the virtual hill course, cross the edge of the pavement at moderate speed. Look for a quick kick toward the tire that leaves the road, a continuing rumble on gravel or soil and a smaller opposite kick on the way back. Rear tires contribute a lighter pulse. Fast suspension compression and tire recontact can also produce a bump on pavement.

After a drive, open **F2** in the garage. **Peak sent** shows the highest force the game successfully requested from the driver since the panel was last closed, as a percentage of the full output range. The reading resets when you close the panel or switch devices. Actual torque at the rim depends on the wheel and its driver settings.

Steering weight increases with road speed and front tire load. The rim lightens as combined front tire force approaches available grip while turning. A slide with more slip at the rear adds a small, progressive pull toward the direction the tail moves. On Mini Rally, crossing a groove or displaced ridge gives a short pulse. A steady groove softens the gravel rumble. Fast suspension compression produces a stronger kick than slow body roll. Road feel at zero mutes these road effects and leaves the steering cues active.

To review a test, enable Pro logging and press **Page Up** at turn-in. In the [telemetry viewer](../../docs/telemetry.md), use **Custom** to plot `ffb_command` on the driver run and `FL_tire_load_N` on the physics run. Check centering first at 5% on the Dynamics Pad. Then use the 670 HP car on Circuit and try a progressively tighter turn, followed by a gentle throttle exit. Use Mini Rally for gravel, grooves and impacts. Record which direction the rear moved, whether the cue helped and whether any impact obscured the steering. Driver-side centering can still be present when game feedback is off.

Only the G920 steering X axis receives forces. The game requests exclusive foreground access to the wheel while driving with feedback enabled. If this fails, it falls back to input alone. Check the feedback row in **F2**, close other wheel apps, check G HUB and the wheel power supply, then save to retry.

## Automated driving tests

From PowerShell in the repository root, run the first command after building the editor module or the second after packaging.

```powershell
.\platforms\windows\Test-Drive.ps1
.\platforms\windows\Test-Drive.ps1 -Packaged
```

The garage test saves a custom setup, then launches a second process to load it and drive on the test pad. The other tests check the stock car's acceleration, braking and steering, simulated controller input, reverse, skidpad collision, circuit handling and a timed climb to the summit. The runner writes fresh JSON reports under `builds\tests\` and fails if the game exits unsuccessfully or a passing report is missing.

Use `-Tests circuit_handling` to check the first right-hand bend with simulated wheel input. The driver brakes into the turn, accelerates and straightens the wheel. The test checks rear slip, distance from the centerline and how quickly the car stops rotating.

Use `-Tests menu` on a PC with graphics support to render the menus offscreen. This optional test clicks through the track picker, Dirt Pad, setup slots, pause and resume, handbrake settings and the wheel panel.

Use `-Tests tire_effects` for an offscreen drive with real tire contacts. It checks rubber and smoke on pavement, the gravel shoulder, dirt and snow tracks during a slide, and a clean patch of ice. The game saves stills in the test run's `Saved/Screenshots` folder.

Use `-Tests dirt_pad` to compare Stable, Sport and Loose at a 54 km/h entry speed on soil and gravel with Dirt tires. The test measures the direction of travel and inward displacement after a 1.8 s powered turn. It also checks wheel contact, peak rear slip, recovery after steering release and the switch back to the paved Dynamics Pad.

Use `-Tests rally` to drive a full Mini Rally lap and check gravel and soil contact at all four wheels, line tracking, rejoining and switching back to the paved circuit.

Use `-Tests rear_lock` to verify both rear wheels stop and recover on soil, gravel, snow, the circuit and the paved pad. The test samples all four wheel speeds and brake torques during a sustained pull with light throttle. On release, each rear wheel must pass through partial slip before reaching 95% of road speed. The test also checks a coasting release on snow.

Use `-Tests pad_features` to drive through a gate cone, check its reset position, measure chassis roll on the bank and compare identical braking inputs on dry soil and in a puddle.

Use `-Tests seasons` to validate the six presets, check pedal brake torque at both axles and drive the jump under engine power in summer and winter. The test checks time with all wheels airborne, upright landings, snow depth and braking on soil, snow and ice. The garage test checks brake bias in saved and legacy setups, preset names, renaming with unsaved changes and setting or clearing a startup slot. The rendered menu test covers the rename dialog and setup help.

The game and editor share the current Windows user's `%LOCALAPPDATA%\CarSim\Saved\Setups` library. Use **Insert → Open Folder** to see the JSON files. Launch with `-CarNoStartupSetup` to skip the saved startup slot once. An explicit `-CarSetupFile` takes precedence. Driving tests use isolated libraries under `Saved/Tests/Setups`.

Use `-Tests rally_brake` to compare the same gravel turn on Dirt tires while coasting and with a 0.30 s pull at each handbrake setting. The report compares rear slip and heading change and checks that rotation settles after release. The simulated wheel test covers handbrake binding, disconnect and loading older profiles.

Use `-Tests brake_turn` to compare both cars in left and right turns on dry soil and packed snow. Each run starts at 14 m/s with Dirt tires, Sport balance, Auto brake bias and both assists off. The test compares coasting with a 0.30 s handbrake pull and a 0.45 s full pedal press. See the [matched runs](../../docs/loose-braking.md) for wheel lock, heading, direction of travel, peak rear slip, left/right symmetry and recovery after release.

Use `-Tests snow_handbrake -ProTelemetry` for a [longer Firm pull on packed snow](../../docs/loose-braking.md#firm-handbrake-on-packed-snow). It uses the Snow & Ice suspension, 58/42 bias, Sport balance and both assists off. The test checks that both rear wheels stop turning, their animation angles stay fixed, the fronts keep rolling and the car rotates into the bend and recovers after release.

Use `-Tests rally_balance` to repeat a 50 km/h turn with lift-off, throttle and a longer 0.65 s handbrake pull on gravel and soil. The test measures peak rear tire slip, heading change, exit speed and residual yaw rate on all three tire types.

Use `-Tests tire_types` to compare braking distances from 10 to 2 m/s on the circuit and Mini Rally opening straights. The test expects Racing to stop shortest on pavement, Dirt on gravel and Street to fall between them on both surfaces. The garage test also checks that an older setup loads Racing tires and that an unknown tire type leaves the current setup intact.

Run `.\platforms\windows\Test-Drive.ps1 -Packaged -Tests wheel_input` to check DirectInput enumeration, simulated G920 calibration, legacy profiles, the strength range, steering weight and road feedback. The test checks each tire at 30, 60 and 120 Hz, drives the pad, then crosses the right shoulder of the hill course using the actual tire contacts. It uses temporary settings and simulated controls and never sends force to hardware. Verify motor direction and strength with the physical G920 using the steps above.

## Windows verification

Tested on December 13, 2026 with Unreal Engine 5.8.4, Visual Studio 2022 Build Tools 17.14.45, MSVC 14.44.35230, Windows SDK 10.0.26100.0 and a GeForce RTX 2060 SUPER.

The seasonal Dirt Pad Windows package passed all 17 default checks and the rendered menu and tire effects tests. Both soil and snow retained tire prints after the slide. The bare ice test produced no tracks or spray.

The 670 hp car recorded 1.23 s with all four wheels airborne in each season and settled upright on all four tires. Measured pedal brake torque matched the selected 61% front bias. A braking pulse from 14.5 m/s left the car traveling at 11.6 m/s on soil, 12.5 m/s on snow and 13.9 m/s on ice.

Both rear wheels stopped while the front wheels kept rolling on all five handbrake tests with light throttle. After release, the 670 hp car reached 95% rolling speed at the rear tires in 0.21 s on gravel, 0.25 s on soil and 0.31 s on snow. A separate coasting release on snow took 0.35 s.

A glancing impact moved a gate cone 7.6 m. The car settled at 15.1° of roll on the bank. Under the same braking input it exited at 12.5 m/s through the puddle and 11.6 m/s on dry soil.

An earlier Windows build passed eight automated checks and was tested for steering, pedal calibration and force feedback on a physical Logitech G920. The latest rally changes have been tested with simulated inputs only.

The original v0.24.0 Shipping build passed its seven automated checks. The simulated driver covered 11,908 m from the Toll House to the summit with zero failures across 29,775 road collision probes. Separate checks confirmed the garage, chase and cockpit views rendered and the audio mixer produced engine sound at idle and under acceleration. The sound check used a temporary profile with background audio enabled.

Before marking Windows supported, test a physical gamepad and run the package on a PC without Unreal Editor installed.

## Audio and telemetry regression checks

In PowerShell from the repository root, after building the editor target, run

```powershell
.\platforms\windows\Test-Drive.ps1 -ProTelemetry -Tests note_sweep,telemetry_review
```

The audio test sends 120 synthetic frames with shift and redline speeds of
8,050 and 9,500 rpm. Expect one second of three-channel float audio at 48 kHz.
The telemetry test resumes driving during export. It checks that the saved
report contains complete driver, physics and setup records. Both tests use
fresh folders under builds/tests.
