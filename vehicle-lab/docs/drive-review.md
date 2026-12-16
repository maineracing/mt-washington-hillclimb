# Drive video and feedback

Start **Open Race Notebook** and use the local page in desktop Edge or Chrome.
Restart an old notebook server after updating. Offline exports and the game's own report do not
include capture controls.

## Record a short run

1. Leave **Drive video** off for a baseline. The notebook never starts sharing
   automatically. Use **Open video** for an existing browser-playable clip.
2. For a recorded pass, start at 720p / 30 fps. The 1080p options request 30
   or 60 fps. These are upper bounds. Choose a new local file outside Git and
   shared folders. Select **Start recording**, then the CarSim window only.
   If the browser lacks the required APIs, record externally and open the file.
3. Audio is optional. Enable **Request shared audio** only if you want it and
   check what the browser offers to share. It can include other applications.
   There is no microphone request. Check for "silent" before the run.
4. Press **Page Up** at a distinct event you can also identify in the clip.
   Avoid pausing during the section. Use a second marker at its end.
5. Use **Stop & save** or the browser's stop-sharing control. Keep the tab
   open until it says **Video off**. Closing early can lose the clip. A slow
   disk can stop the recording early. Check the final status. The browser
   writes the file directly with a bounded queue. Clips are excluded from
   Notebook sync, exports and the local HTTP API.

## Replay with or without a camera

Press **Page Down** after driving to flush the logs. In the Race
Notebook, refresh Recordings, open the session and choose a driver run in A.
Select **Replay → Play**. This works with standard and Pro driver logs.
Reports newly built with scripts/telemetry_report.py also include Replay.
The in-game HTML snapshot and older exports stay unchanged.

The car points right and the grid rotates with its heading. Mint shows the
last eight seconds on A. Choose B on the same course to draw its line in
blue. Paths come from recorded positions. Speed uses the viewer's horizontal
speed channel. Missing wheel signals show a dash.

Drag the slider, click the speed history, step by sample or jump to an
event. Consecutive laps advance automatically unless you clear the checkbox.
Use elapsed time for playback.

## Sync Camtasia

1. Leave Notebook capture off. Include the top center of CarSim in the
   recording. While driving press **Page Up** near the start and again
   near the end. Watch for **EVENT 001 SAVED** and **EVENT 002 SAVED**.
   The numbers increase with each marker. Camtasia can start at any time
   before the first marker.
2. Export a normal-speed MP4 (H.264 video, optional AAC audio). Keep cuts,
   pauses and speed changes out of the measured section. Use separate
   clips between game pauses. Trimming the ends is fine if you retain the
   markers.
3. Open the matching driver log in Notebook. Click **Open video** and
   pause on the first frame showing the first banner. Use the 0.1 s and
   17 ms buttons for fine adjustment. Choose that EVENT in the video
   panel and press **Align here**. The video now drives replay across laps.
4. Pause on the first frame of the later banner. Choose its number and
   press **Check second marker**. The viewer reports drift in milliseconds
   and applies a linear correction. It rejects reversed points, intervals
   below one second and corrections over 2%. Check a middle event too,
   because a pause can look like a small clock change.
5. Without a marker, pause at a distinctive visible event, pin the matching
   telemetry sample and choose **Pinned sample in A → Align here**.
   **Unlink** clears the mapping. Alignment is approximate because frames,
   HUD updates and telemetry samples have separate timing.

Reopen the same clip and CSV at the same Notebook address in the same browser
profile to restore synchronization. The browser stores the alignment by clip
name, size, modification time and CSV name. It retains no permission to open
the video. Video and alignment data do not travel with synced notes.

Choose **Add feedback**, describe what you felt and save the note. It links
to the sample and includes the video position. Save or clear earlier drafts
first. Notes follow normal manual sync and export rules. **View telemetry**
returns to the sample and seeks an open aligned clip.

## Check for lag

Use real-time driving, keep the notebook open for both conditions and leave
video playback paused. Warm up the course, use the same build, car, graphics,
weather, line, target speed and starting surface. Keep Pro on for both passes.
Reset before each run. Mark the same two landmarks with Page Up. Alternate
three pairs with video on and off. Start and stop recording outside the markers.

In **Check for lag** choose A with video and B without. Enable the marker
option. Review duration, average game rate, p99 and peak interval, and count
over 33.3 ms. A warning flags a rate loss of at least 5% or p99 growth of at
least 10%. These are screening thresholds. Compare repeats and driver notes
before drawing conclusions. Reduce quality or leave video off if results
worsen consistently. Record the preset, metrics and any steering delay in
the note.

The panel uses driver dt_s where physics_step is present. It needs at least
100 intervals and rejects mixed rates within the selected window, 20 Hz
driver logs and solver logs. These are simulation-clock measurements.
Frame caps, pauses, fixed steps and clock clamping can hide stalls. For
display timing, use a separate frame presentation trace. Measuring input
latency requires a separate input-to-display test. Live capture drops are
reported only when exposed by the browser. Missing counters do not mean zero.
Hardware encoding and performance on a given machine are unverified.

## Synthetic check

Run `python -B scripts/test_drive_review.py` on Windows or set CHROMIUM to a
desktop Chromium executable. This uses a temporary profile, a generated
canvas and a browser-private test file. It exercises the real browser encoder
and player with simulated picker and sharing calls. It never captures your
desktop. Real game performance, audio availability and chooser behavior
need separate verification.
