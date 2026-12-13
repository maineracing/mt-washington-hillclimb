# Mount Washington Hillclimb in the browser

This folder is self-contained. You can work on the game, graphics, controls or leaderboard without Unreal, Blender, a ChatGPT account or a package install.

## Run the game

With Node.js 24 or newer, run these commands from the repository root.

```sh
cd browser
node serve.mjs
```

Open [the local game](http://127.0.0.1:8148/). Refresh the page after changing the client. Restart the server after changing the leaderboard. The server listens on loopback and stores local scores in the ignored `scores.sqlite` database. Use the `PORT` environment variable to choose a different port. To work on just the client you can also serve `public/` with a static web server. Only personal bests will work in that mode.

To download just this folder, use a sparse checkout.

```sh
git clone --filter=blob:none --sparse https://github.com/maineracing/mt-washington-hillclimb.git
cd mt-washington-hillclimb
git sparse-checkout set browser
```

## Drive

Select **Start climb** and accelerate through the first gate. The gearbox shifts automatically. Tap steering for small corrections and brake before tight bends. Suggested speeds are estimates. **Practice** starts a single timed sector. On touchscreens, hold the steering and pedal buttons.

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Accelerate and brake | W and S or up and down | RT and LT | R2 and L2 |
| Steer | A and D or left and right | Left stick | Left stick |
| Change view | C | Y | Triangle |
| Rejoin (+5 seconds) | E | D-pad up | D-pad up |
| Restart current run | R | X | Square |
| Pause or resume | P or Escape | Menu | Options |
| Navigate and select | Tab and Enter | D-pad and A | D-pad and Cross |
| Leaderboard on title screen | Trophy button | Y | Triangle |

Pair a controller with your device, focus the page and press a button. Check **Controls** for detection. The game uses the browser's standard gamepad mapping. Custom pedals, wheels and nonstandard button layouts need separate bindings. Open the game directly in a browser if an embedded view blocks controller access. WebGL 2 enables 3D graphics. Canvas mode uses the same simulation and timing.

## Shared times

After a full climb, optionally enter two or three letters and select **Post time**. On a controller, focus the initials field, use left and right to cycle letters and the bottom face button to advance. The top ten fastest sets of initials appear on the leaderboard. Players with the same initials share a record. Practice never submits times. Personal splits are saved in the current browser.

The server checks a single-use start ticket, elapsed wall time, plausible splits and recovery increments. The client reports times, so use this board for casual competition. Only initials, the fastest finish time and its timestamp are retained on the board. Unused start tickets expire after 24 hours and are cleaned up when a new run starts. The local database is independent of the hosted one.

## Contribute

Run both checks from this folder before opening a pull request.

```sh
node test.mjs
node test-board.mjs
```

| Files | Purpose |
| --- | --- |
| `public/drive.mjs`, `test.mjs` | Fixed-step driving physics, gate timing and simulated runs |
| `public/main.mjs`, `public/controller.mjs`, `public/audio.mjs` | Race loop, controls, menus and sound |
| `public/world.mjs`, `public/car.mjs`, `public/scenery.mjs` | WebGL course, car and fallback renderer |
| `public/index.html`, `public/style.css`, `public/scores.mjs` | HUD, menu and score submission |
| `leaderboard.mjs`, `drizzle/`, `test-board.mjs` | Shared score API, schema and tests |
| `serve.mjs`, `local-db.mjs` | Local HTTP server and SQLite adapter |

Keep browser changes inside this folder. Include the browser and input device you checked, and a screenshot for visual changes. Keep local databases and generated builds out of commits. Add new schema migrations in order instead of editing an applied migration.

## Assets and simulation

The browser model uses a 120 Hz simulation in road coordinates, the hill car torque curve, six ratios, tire radius, altitude, drag and downforce. Steering assistance and simplified grip, gravel and edge collisions keep it playable on keyboards. The native garage, detailed cockpit, reverse and per-wheel Chaos simulation are desktop features.

The car mesh and renders are adapted from the Project Midnight model. The alignment is derived from © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Each row of [road.json](public/road.json) gives east, elevation, south and pavement half-width in metres. Horizontal coordinates are relative to EPSG 26919 easting 316176 and northing 4904508. Rows start 60 m before the timing line at 2 m intervals. Terrain uses NH GRANIT lidar. The [Three.js license](public/vendor/LICENSE) and [Barlow license](public/vendor/Barlow-OFL.txt) are bundled.
