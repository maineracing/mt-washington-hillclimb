# Vehicle Lab data logger

Click **Telemetry** next to **Tires** on the top bar. Move the pointer to the top to reveal it while driving. You can also use **Esc → Telemetry**, select **Telemetry** from Controls or press **Page Down**. From the driving screen, **LB/RB** moves the controller highlight and **A** selects. Each shortcut pauses the sim and opens the latest recording in your browser. Return to the game and press **Esc** to resume.

The game opens its own public viewer. Launch the companion app separately to use the notebook and advanced channels.

## Local race notebook

For [manual two-way sync](../README.md#manual-sync-between-windows-and-mac), click **Sync now** on the sender and then on the receiver. The app polls local status only during a requested transfer. Saving notes does not initiate a transfer.

Run `python -B scripts/notebook.py` (Python 3.9+, standard library) or use the [Windows or Mac launcher](../README.md#start). Keep the terminal open while using [the app](http://127.0.0.1:8149/). Ctrl+C stops it. Windows uses `%LOCALAPPDATA%\CarSim\Saved\Telemetry` and `%LOCALAPPDATA%\CarSim\Saved\Notebook\notes.sqlite3`. To review editor or test profiles, pass `--logs path/to/Saved/Telemetry` and optionally `--db path/to/notes.sqlite3`. Use a dedicated database. No service runs inside the game.

1. Drive a run. Press **Page Down** to flush the buffers or exit normally. Return to the notebook and click **Capture latest setup**. It scans simulator filenames newest first, skips garage-only recordings and saves the last sample of the most recent moving driver run. The viewer requires three samples and speed above 4 km/h. The capture reflects the setup that was driven. Unsaved garage edits and unflushed data are unavailable.
2. Expand **Car, controls & track**. Check the route, setup revision, car, tire, driver aids and garage values. New builds record the hill sequential preference, handbrake level and enabled Windows wheel profile, including pedal calibration, dead zones, steering lock, feedback and button bindings. A saved preference does not establish which input device the driver used. Fixed keyboard and gamepad mappings are outside the snapshot. For older logs, the app can attach the current wheel preference from the sibling Wheel folder, marked separately. Unknown historical settings stay unknown.
3. Click **Edit** to add impressions, times and a build label. Use **Open session** to load a specific driver log and optional Pro log. **Link current runs** attaches the selected comparison to a draft. **View telemetry** can reopen original local files. Moving or deleting logs leaves the saved snapshot intact. Keep the CSV and JSONL files for plots.

The SQLite app and standalone reports have separate storage. Transfer earlier browser notes with **Export JSON** and **Import JSON**. The app accepts notebook updates up to 16 MiB. Export a backup before moving computers. Notes and exports may include wheel calibration and bindings.

While running, the server listens on IPv4 loopback only. Local programs can read `GET /api/notes` for the versioned notebook, `GET /api/library` for files and the current wheel preference, and `GET /api/log/<filename>` for a simulator recording. The app saves through `PUT /api/notes` with the last read version. Stale writes return HTTP 409. The app does not send commands back to the car. Run `python -B scripts/test_notebook.py` for database and HTTP checks.

Racing Research at `60afa02`, `specifications/bump.md` and section 4 of `docs/chrono-vdrift-review.md` informed preserving run identity, setup and control conditions. Capture uses recorded values and units, with no substitution from the Racing tire baseline or parameter provenance estimates.

## Setup, race and sim notes

For standalone use, open the same [local viewer](../web/telemetry.html) in the same browser profile each time. Open your CSV and matching setup JSONL together. **Capture setup** saves run A at the pinned point or its final sample. You can also start without a recording and link one later.

1. Select the test in A and optionally the baseline in B. Align matching runs and click a point on the plot to pin it. Expand **Setup, race & sim notes**. Check the filenames and original sample times. Use **Link current runs** to refresh the selection after moving the cursor or changing runs. Without a pin, or outside a run's range, the link uses that run's first sample.
2. Choose **Car & setup**, **Race** or **Simulator**. Give the test a title. Record what you changed, conditions, driver impressions, measured results and what to try next. For example, compare the same corner at matched entry speed and record rear lock duration separately from steering feel. Mark the outcome and save.
3. Search by title, car, file, version or outcome. **Edit** keeps the original links until you replace or unlink them. A/B notes summarize changes from B to A in shared garage settings and road wear. Expand the snapshot for recorded metadata. **View telemetry** returns to A's sample when the original logs are loaded. Keep the CSV files and their original names. Notes contain sample references and setup snapshots, not whole traces.

New desktop builds write `sim_version` from ProjectVersion alongside `engine_version`. Older recordings show an unknown sim version. Use the build label for a commit, local experiment ID or older version. Several builds can share a project version.

Browser storage can be isolated by report path, cleared or disabled. **Export JSON** backs up all notes, including setup metadata. Keep the export separate from the recording. **Import JSON** merges entries by ID and keeps the most recently edited copy. Importing an older backup can restore deleted entries. Notes are stored separately from the HTML report.

## Read a corner

For a Windows wheel session, select the **Driver** run and open **Feedback** to compare steering, front grip, rear slip, road cues and rut depth. Check the run label for **Virtual wheel** or **G920 requests**. Select the **Physics** run and open **Support** to distinguish a ray hit from a loaded tire. Both tabs appear only when those channels are present. To open a saved recording directly on the wheel plots, run `python scripts/telemetry_report.py path/to/drive.csv --wheel`.

1. Press **/** and click **20 Hz / PRO** until it shows **PRO 120 Hz**. Resume, approach the same cone at the same speed and press **Page Up** just before turn-in. Markers are numbered across the session. Press **R** between attempts so each has its own setup revision.
2. Drive the bend once coasting, once with a brief lever pull and once with the brake pedal. Keep the car, tire, brake settings and aids fixed. Repeat in the opposite direction.
3. Click **Telemetry**. The game pauses in Controls and saves an offline HTML report. Select a **PRO** run for **A** and the control for **B**. Pick **First marker** to align the turns. Use **First handbrake** only when both runs have a lever event.
4. Under **Braking**, find the rear lock event and check each wheel's speed against the car. Under **Driver**, compare yaw rate and body slip at the same cursor position. Under **Tires**, check whether the rear loses lateral force as braking force rises. Check the front tires too. Front lock can reduce steering response.
5. Click to pin the cursor. Use the arrow keys for single samples, drag to zoom or double-click for the full run. Click a point on the path or acceleration plot to inspect it. **Export A** saves the visible rows of the original CSV with their original time stamps.

**Chassis** shows compression, damper velocity, loads and body motion. Try aligning two jumps at **First landing** to compare the front and rear impacts. **Rally** shows elapsed time A minus B when a distance axis and a reference are available. Positive values mean A took longer to reach that point. Use stage or lap position from the driver log for matching routes. Distance driven follows the car's actual line, so different lines can put the cars at different corners. **Custom** plots any five numeric fields from A, with the same fields overlaid for B where available.

## Files and timing

Use **Controls → Log Folder**. Windows Shipping normally saves under `%LOCALAPPDATA%\CarSim\Saved\Telemetry`. Editor and test profiles have their own `Saved/Telemetry` folder. Keep files with the same session stem together. Drop them onto [the viewer](../web/telemetry.html) or any saved report. The viewer works locally without a server or network access.

| File | Recorded information |
| --- | --- |
| `<session>.csv` | 123 columns, preserving the previous 109 in order. Post-physics frames with driver commands, course progress, timing, acceleration, wheel readings, surface, markers and steering feedback. Standard mode targets 20 Hz with extra event samples. Pro writes each game frame. |
| `<session>.csv.physics.csv` | 132 columns from the solver in Pro. The first 122 retain the previous layout. Ten more capture ray hits, suspension displacement at those hits and front support before the anti-roll bar. |
| `<session>.csv.setups.jsonl` | Setup revision, engine version, active car, configured parameters, driver aids, effective brake capacities, differential setting and model details. |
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
