# Vehicle Lab data logger

Click **Telemetry** next to **Tires** on the top bar. Move the pointer to the top to reveal it while driving. You can also use **Esc → Telemetry**, select **Telemetry** from Controls or press **Page Down**. From the driving screen, **LB/RB** moves the controller highlight and **A** selects. Each shortcut pauses the sim and opens the latest recording in your browser. Return to the game and press **Esc** to resume.

The game flushes the recording when you request a report. You can resume
while the report saves in the background. Driving after that point appears
in the next snapshot. Repeated requests during a save use the same pending
report.

## Read a corner

1. Press **/** and click **20 Hz / PRO** until it shows **PRO 120 Hz**. Resume, approach the same cone at the same speed and press **Page Up** just before turn-in. Markers are numbered across the session. Press **R** between attempts so each has its own setup revision.
2. Drive the bend once coasting, once with a brief lever pull and once with the brake pedal. Keep the car, tire, brake settings and aids fixed. Repeat in the opposite direction.
3. Click **Telemetry**. The game pauses in Controls and saves an offline HTML report. Select a **PRO** run for **A** and the control for **B**. Pick **First marker** to align the turns. Use **First handbrake** only when both runs have a lever event.
4. Under **Braking**, find the rear lock event and check each wheel's speed against the car. Under **Driver**, compare yaw rate and body slip at the same cursor position. Under **Tires**, check whether the rear loses lateral force as braking force rises. Check the front tires too. Front lock can reduce steering response.
5. Click to pin the cursor. Use the arrow keys for single samples, drag or use the wheel to zoom, hold **Shift** and drag to pan, or double-click for the full run. Click a point on the path or acceleration plot to inspect it. **Export A** saves the visible rows of the original CSV with their original time stamps.

**Chassis** shows compression, damper velocity, loads and body motion. Try aligning two jumps at **First landing** to compare the front and rear impacts. **Rally** shows elapsed time A minus B when a distance axis and a reference are available. Positive values mean A took longer to reach that point. Use stage or lap position from the driver log for matching routes. Distance driven follows the car's actual line, so different lines can put the cars at different corners. **Custom** plots any five numeric fields from A, with the same fields overlaid for B where available.

## Files and timing

Use **Controls → Log Folder**. Windows Shipping normally saves under `%LOCALAPPDATA%\CarSim\Saved\Telemetry`. Editor and test profiles have their own `Saved/Telemetry` folder. Keep files with the same session stem together. Drop them onto [the viewer](../unreal/CarSim/Content/Data/telemetry.html) or any saved report. The viewer works locally without a server or network access.

| File | Recorded information |
| --- | --- |
| `<session>.csv` | 123 columns, preserving the previous 109 in order. Post-physics frames with driver commands, course progress, timing, acceleration, wheel readings, surface, markers and steering feedback. Standard mode targets 20 Hz with extra event samples. Pro writes each game frame. |
| `<session>.csv.physics.csv` | 132 columns from the solver in Pro. The first 122 retain the previous layout. Ten more capture ray hits, suspension displacement at those hits and front support before the anti-roll bar. |
| `<session>.csv.setups.jsonl` | Setup revision, available simulator and engine versions, control settings (including enabled Windows wheel calibration and bindings), active car, configured parameters, driver aids, effective brake capacities, differential setting and model details. |
| `<session>.html` | Latest Telemetry snapshot. This includes the selected session data, so sharing a report shares the recordings inside it. |

Standard logging is the startup default. Launch with `-CarLogEveryFrame` to start in Pro. Switching modes affects the current session. At the tested 120 Hz the physics file alone grows by about 5 MiB per minute. Logging is buffered. The physics thread queues samples and the game thread formats batches. A background writer appends driver, physics and setup data in submission order. Markers stay pending until the corresponding rows reach disk. A review captures the rows submitted through the request, even if you resume before the HTML is ready. Normal exit waits for the last writes.

Each file can have up to 4 MiB of unconfirmed data, including queued batches. The HUD shows **Log retrying** after a write failure. Retries check any partial prefix before appending the remaining bytes. **Log incomplete** means a batch or sample was lost. Use `dropped` and the step sequence to check for missing samples.

The in-game report embeds the most recent 24 MiB of each CSV when a file is larger. The raw files stay intact. The viewer accepts dropped CSV files up to 128 MiB each. For a full offline report, including a user-selected starting view, use Python with enough memory for the recordings.

```sh
python scripts/telemetry_report.py drive.csv --revision 9 --compare 10 --start 1.2 --output corner.html
python scripts/telemetry_report.py drive.csv --revision 13 --compare 11 --landing --output jump.html
```

The revision numbers above are examples. Older logs can supply estimates of body slip, horizontal acceleration and yaw rate. The viewer marks high rear brake torque in these logs. Lever input and wheel speed cannot be recovered from that signal.

## Reading the signals

**Road** appears for new Mini Rally Pro traces. A change to **Esc → Mini Rally → Road Wear** during a run starts a new setup revision. Its `road_wear` flag in the setup log records whether the road evolves. With wear off, the wear channel reads zero while the original terrain and surface grip still vary. Compare two passes with **Distance driven**. Per wheel, `road_grip` is a multiplier on top of the tire and material response, shown as a percentage. `wear_mm` is the net change since the course loaded, positive for material cut away and negative for displaced gravel piled up. The initial ruts are part of the baseline. A tire samples the previously published surface. Fresh cuts appear after the car has cleared the section. Other venues leave both columns blank.

- Use actual `time_s` and `dt_s`. The driver clock is simulation time. The Pro clock starts with the physics vehicle and advances by each actual solver step, including steps while Pro is off. The viewer starts each run at zero and splits on setup, lap, rejoin or a Pro step gap. Match a driver's `physics_step` to `step` within the same session and `setup_revision` for the latest drained sample. Asynchronous wheel outputs can lag the chassis. A frame and a physics sample with a shared marker can differ by a step or more.
- Pro records the pose and velocity entering the step, the current tire solve and wheel speed after the brake and spin-up correction. The driver file records requested controls. Pro controls include the simulator's input shaping and automatic braking. Lever levels 0, 1 and 2 mean Gentle, Normal and Firm.
- World and vehicle axes follow Unreal. Body X points forward, Y right and Z up. Positive yaw around world Z turns right. Body slip is the angle of velocity relative to the car, positive toward the right and blank below 1 m/s forward. Speed in the viewer is horizontal speed. `speed_m_s` is signed forward speed.
- Body acceleration is the change in world velocity at the center of mass, rotated to body axes and divided by 9.80665 m/s². The vertical channel is near zero when stationary and near −1 g in level free fall. Tests that assign a starting velocity can produce a large spike. Inspect the actual maneuver separately. Summary braking and cornering are peak 0.2 s averages with at least two wheels in contact. Braking also requires at least 10% pedal or a lever request and 5 km/h. Plots retain individual samples.
- Wheel order is FL, FR, RL, RR. Slip ratio is `(tread speed − road speed) / road speed` in the wheel's forward direction. It is blank out of contact and at absolute road speeds up to 2.5 m/s. Rear lock flags both rear wheels within five percentage points of −100% after rolling. Lock ends when either leaves that band. This can precede full recovery. Axle slip graphs show the larger absolute wheel angle. An air event requires all four wheels off the ground for at least 0.1 s at over 15 km/h and a subsequent contact.
- Pro wheel compression uses solver displacement. The compliant 670 HP suspension adds 2.5 cm of droop (`extra_droop_cm` in setup metadata). The driver channel uses the normalized suspension output scaled by wheel travel. Compare like channels. Damper speed is the change in solver displacement across contiguous grounded samples, positive in compression. Wheel forces are in N and hub torque is in Nm. Grip used is the resultant in-plane force divided by the modeled force limit. The configured rear drive share is nominal. Delivered torque changes with the drivetrain and rear disconnect.
- The driver `*_contact` field comes from the road trace. The solver `*_contact` field comes from Chaos after applying load. Around zero load these flags can differ. Use `*_trace_hit`, `*_trace_compression_cm`, `*_tire_load_N` and `*_limit_N` together in **one solver row**. The compliant race model also records front spring and damper support after the zero floor and before bar transfer in `FL_pre_bar_N` and `FR_pre_bar_N`. Blanks mean unavailable. The frame's `physics_step` is the latest drained step and can lead the displayed wheel state.
- In a Windows Pro trace, `ffb_source` is `g920` for a DirectInput request, `virtual` for a scripted drive using steering input at 50% strength, or `off` when there is no recorded command. Standard logging leaves the channels empty with source `off`. The virtual calculation never opens a device. Its input can differ from the calibrated wheel turn. A hardware run uses wall time and the saved wheel settings.
- `ffb_turn` is positive right. `ffb_front_use` sums front in-plane force magnitudes and divides by total available front grip. `ffb_rear_slip_deg` is signed from rear motion. `ffb_grip` scales the steering weight. `ffb_counter` is the rear slide cue before load and speed scaling. `ffb_rut_mm` is the largest absolute groove plus wear depth at a loaded tire. `ffb_groove` and `ffb_impact` are the raw groove crossing and suspension or surface edge signals. `ffb_road` includes rumble, speed and the road slider.
- Compare normalized `ffb_command` to `ffb_limit_pct / 100`. Only a hardware attempt has a polarity-adjusted `ffb_motor_request` and `ffb_api_ok`. Success includes stop commands and foreground suppression. Actual rim torque and the driver's impression require separate checks.
- Forces, clipping, grip limits and torque are model diagnostics. No brake pressure, tire temperature, wear or tire pressure sensor is simulated here. Blanks in the new derived channels indicate unavailable measurements.

## Verification and research

The working Racing Research checkout at `60afa02`, `docs/chrono-vdrift-review.md` section 4 and `specifications/bump.md`, informed mirrored controls, run identity, actual timing and unavailable signals. The separate bump experiment and its measurement window are unchanged. See [baseline](../configs/baseline_setup.json), [assumptions](../configs/parameter_provenance.json) and [the matched braking protocol](loose-braking.md). The reference setup uses Racing tires. This comparison uses Dirt, Sport, auto brake bias and both aids off, with 1,120 kg, 58% front weight, 50 cm CG height and 1,500/1,000 Nm garage brake settings. These are model inputs.

```powershell
node scripts/test_telemetry.mjs
.\platforms\windows\Test-Drive.ps1 -Packaged -ProTelemetry -Tests controller,brake_turn,rear_lock,rally_brake,rally_balance,dirt_pad,seasons,rally,menu
# Replace the example directory with the path printed by Test-Drive.
node scripts/test_telemetry.mjs "builds/tests/d1a18c8c-2f99-4437-9835-7722d9d6f3f2"
```

The standalone test covers the parser, legacy estimates, gap handling, acceleration windows, air and lock events. The optional directory check audits both brake-turn files for 12 runs per car, actual 120 Hz intervals, no lost steps, matching markers, wheel response and valid frame links.

On 14 December 2026 Windows Shipping builds `14C3B07F` and `3ECDF4D7` ran the same 24 turns across both profiles. The local comparison sets are `telemetry-1214/control`, `standard` and `final` under `builds/tests`. Entry speed, yaw and exit speed matched at reported precision. Peak rear slip differed by at most 0.022° across the comparisons and sampled wheel speeds varied by up to 0.83 rad/s. The installed Pro test batch `d1a18c8c` passed all ten checks. Its 46,605 solver rows reported zero queue drops. This establishes local simulator behavior under scripted inputs.

For the 670 HP car's right turn on snow at about 50 km/h, the matched Pro runs from the local `telemetry-1214/final` set produced these peaks after the scripted speed initialization. The 1,000 Nm rear setting becomes 800 Nm per wheel in this profile before automatic proportioning. Handbrake torque is on a separate circuit.

| Input | Revision | Peak yaw rate | Peak rear tire slip angle |
| --- | --- | --- | --- |
| Coast | 8 | 20.4°/s | 1.0° |
| Handbrake | 9 | 36.5°/s | 12.4° |
| Full pedal | 10 | 29.7°/s | 8.4° |

A useful next Racing Research experiment is to match synchronized wheel speeds, steering, front and rear brake pressures, lever travel, damper travel and GPS/IMU on a closed test site. Repeat coast, foot brake and lever turns in both directions on the same loose surface and a repeatable crest. Record tire type, pressure, temperature and surface condition. Compare time to rear lock, recovery, yaw gain, speed loss, takeoff and landing timing. Keep the physical sensor uncertainties and the simulator-only diagnostics separate.
