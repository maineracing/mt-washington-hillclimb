# Gravel, dirt and snow tire sounds · 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

The local preview `previews/gravel-dirt-snow.wav` compares three surfaces. Gravel starts at 0 seconds, dirt at 4.5 and packed snow at 9. Each pass starts with straight rolling, moves into a sideways slide, recovers and ends with both rear wheels locked. The recordings retain their relative levels, with 25 ms fades at the cuts.

## What changed

The original voice used one gravel sound across all three surfaces. The [new axle renderer](../unreal/CarSim/Source/CarSim/TireAudio.h) mixes each wheel's contact independently. Gravel adds short impacts and a rough grinding sound, soil adds a lower rumble with slower impacts, and snow adds a muted crunch with a brushing sound during slides. The [game thread](../unreal/CarSim/Source/CarSim/CarDrivingAudio.cpp) checks winter conditions before consulting the material underneath the snow. At a frozen pool, coverage from the same [shoreline function](../unreal/CarSim/Source/CarSim/CarDirtGround.h) used for grip fades the snow into a quieter hiss.

In the steered wheel frame, X points forward and Y points right. Chaos supplies signed tread minus road speed and lateral speed in cm/s. The audio code converts them to m/s and converts spring force to N. Each loaded tire contributes rolling, scattering and scraping levels. Slip direction is resolved in reverse too. A lightly loaded locked wheel was hard to hear in the first trial. Scaling the noise power with the load weight kept the cue audible at the roughly 730 N rear load recorded during lock. The vehicle model, tire grip and assists are unchanged.

## Matched drives

The Racing Research review (`../racing-research/docs/chrono-vdrift-review.md`) at `60afa02` recommends matching inputs, surface and assists. The reference pins (`../racing-research/references.lock.json`) are Chrono `9faf13dd8f11` and VDrift `b4338c00ae84`. No measured surface recordings or acoustic calibration were available in Racing Research. The sounds and thresholds are synthesized design choices. No external sound assets were imported.

The [grip_loose test](../unreal/CarSim/Source/CarSim/CarGripAudioTest.cpp) ran on CarSim `c3b7b8c` with local changes, Unreal 5.8.4 Win64 Development editor at 120 Hz and 48 kHz stereo. It used the Dirt Pad with the 670 HP car, Dirt tires, Sport balance, Auto traction control and High ABS. The [baseline setup](../configs/baseline_setup.json) specifies Racing tires. The active pad setup has a 65% nominal rear torque share and effective front/rear brake limits of 1,500/800 Nm per wheel. Mass and front weight fraction remain [assumed](../configs/parameter_provenance.json) at 1,120 kg and 58%.

The test holds forward speed at 14 m/s and caps the imposed sideways speed at 5 m/s. Each dry lane has four verified contacts. The test checks lateral slip and rear wheel speed during handbraking. The engine is muted and tire volume is 100%. This is a controlled mixer test with live contacts. Imposed chassis motion limits what it can establish about normal driving.

Original run (`builds/tests/tread-loose-before/grip_loose.json`) `20261214_203007_20040` and revised run (`builds/tests/tread-surfaces/grip_loose.json`) `20261214_203531_10836` have the same exported vehicle speed at all 324 telemetry samples. Four rows differ in other telemetry. RMS values below are digital signal amplitudes in the first 10%, 30–40% and final 20% of each four-second recording.

| Surface | Original roll / slide / lock | Revised roll / slide / lock | Revised peak |
|---|---|---|---|
| Gravel | 0.0611 / 0.1288 / 0.0976 | 0.0362 / 0.0715 / 0.0492 | 0.305 |
| Dirt | 0.0590 / 0.1378 / 0.0960 | 0.0236 / 0.0586 / 0.0357 | 0.253 |
| Snow | 0.0616 / 0.1406 / 0.0990 | 0.0142 / 0.0342 / 0.0221 | 0.163 |

The original build failed the new surface separation test. Its ratio of successive-sample difference RMS to overall RMS was 1.26–1.27 across all three recordings. The updated gravel, dirt and snow ratios were 0.98, 0.39 and 0.54. This measure emphasizes high-frequency energy. The test requires gravel to exceed dirt by at least 30%, and rolling on snow to be at least 15% quieter in RMS than rolling on dirt. Sliding and rear lock must each raise the level above rolling on that surface.

All six Unreal runtime checks (`builds/tests/tread-surfaces/`) passed. They covered the three surfaces, a gravel shoulder, pavement braking with ABS and lockup, front slip, rear slip and the full hill mix. The eight-second hill recording (`builds/tests/tread-surfaces/hill_sound.json`) peaked at 0.477 of digital full scale. Wheelspin and the transition to ice were checked separately in the standalone renderer. The local Development editor was rebuilt. This run did not cover a packaged release or the browser.

| Individual recordings | Original | Revised |
|---|---|---|
| Gravel | Before (`builds/tests/tread-loose-before/grip_loose/Saved/Tests/grip_loose_gravel.wav`) | After (`builds/tests/tread-surfaces/grip_loose/Saved/Tests/grip_loose_gravel.wav`) |
| Dirt | Before (`builds/tests/tread-loose-before/grip_loose/Saved/Tests/grip_loose_dirt.wav`) | After (`builds/tests/tread-surfaces/grip_loose/Saved/Tests/grip_loose_dirt.wav`) |
| Snow | Before (`builds/tests/tread-loose-before/grip_loose/Saved/Tests/grip_loose_snow.wav`) | After (`builds/tests/tread-surfaces/grip_loose/Saved/Tests/grip_loose_snow.wav`) |

## Source checks

All five Windows MSVC tests passed. The [audio test](../scripts/test_tire_audio.cpp) covers both axles at 44.1 and 48 kHz, including speed, slip severity, load, split contacts, snow-to-ice blending, reverse, stopped and unloaded tires. The telemetry, shared assets, venue, importer and source-only Windows launcher checks passed.

## Follow-up for Racing Research

Compare fixed-gain cabin and wheel-arch audio from controlled runs at 14 m/s on known aggregate, dry soil and packed snow. Keep the tire, pressure and microphone placement fixed. Record the tire load, tread and road speed, lateral velocity, brake input and surface condition, including snow depth and temperature. Compare band levels, impact rates and changes from rolling to slip. These measurements would help calibrate the relative levels and texture.
