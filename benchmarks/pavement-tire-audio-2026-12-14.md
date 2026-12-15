# Pavement tire audio · 14 December 2026

> Archived experiment. Paths under `builds/` and `previews/` refer to local files. See the [benchmark guide](README.md) to rerun the current checks.

Local preview `previews/pavement-tire-progression.wav` · Local preview `previews/pavement-lockup-before-after.wav`

The first local clip uses the [axle synthesizer](../unreal/CarSim/Source/CarSim/TireAudio.h) in isolation. It ramps cornering slip, wheelspin and brake slip in three five-second segments. Road speed stays at 20 m/s, load at 3,500 N and the rolling bed at 0.64. The second clip uses two Unreal master recordings at their original level, with silence trimmed between stops.

## What drives the sound

The previous audio input took the largest absolute slip speed on each axle, reaching full strength at 3.7 m/s. At 20 m/s that meant 18.5% braking slip and a locked wheel both requested the same sound. The HUD and controller still use the original input.

The [new mixer](../unreal/CarSim/Source/CarSim/CarDrivingAudio.cpp) reads each grounded wheel before combining voices by axle. In the steered wheel frame, X is forward and Y is right. Chaos reports tread speed minus road speed in cm/s, with signed lateral velocity in cm/s. The mixer converts to m/s, resolves the direction of travel, converts the spring force to newtons and the slip angle to degrees. Tire movement across the road adds scrub. Spin lifts the pitch. With braking torque, increasing tread speed loss brings in a lower note, starting at 55% slip and reaching full strength at 98% for a loaded wheel at speed. The level and pitch fall as the car slows. The tread resonance, thresholds and time constants are design choices.

## Evidence and scope

The Racing Research review (`../racing-research/docs/chrono-vdrift-review.md`) at `60afa02` recommends matching surface, motion and assists and distinguishing available slip channels. Its reference manifest (`../racing-research/references.lock.json`) pins Chrono `9faf13dd8f11` and VDrift `b4338c00ae84`. The research checkout contained no measured tire acoustics. I used CarSim's own wheel data and matched drives. No external assets or reference code were imported.

CarSim `c3b7b8c` with the existing local changes, Windows Development editor 5.8.4-58902052, fixed 120 Hz, offline stereo at 48 kHz. The Dynamics Pad used the active Lab configuration with Racing tires, 1,120 kg mass, 58% front weight and 1,500/1,000 Nm service brake limits per wheel. These [baseline values](../configs/baseline_setup.json) are [assumed](../configs/parameter_provenance.json). The hill mix used the 670 HP preset. No vehicle setup or physics inputs changed.

## Checks

The [standalone test](../scripts/test_tire_audio.cpp) checks both axles at 44.1 and 48 kHz, including increasing signal levels at 10, 20, 40, 60, 80 and 100% braking slip, four lateral speeds and four wheelspin speeds. It checks release, reverse, a stationary burnout, a loose shoulder beside pavement and unloaded contacts. The Windows MSVC source checks passed along with telemetry, venue, importer and source-only launcher checks.

The [Unreal test](../unreal/CarSim/Source/CarSim/CarGripAudioTest.cpp) starts each straight stop at 22.5 m/s, coasts for 1.05 seconds, then applies full brake with ABS High or Off. Engine volume is zero and tire volume is 100%. The recording starts 0.35 seconds after the speed injection. Compare seconds 1.80–2.40 and 2.82–3.06 of each six-second WAV. The last 1.2 seconds cover rest. Values below are linear RMS amplitudes, independent of speaker volume.

| Measurement | Original | Revised |
|---|---:|---:|
| High ABS under braking | 0.01240 | 0.01240 |
| ABS Off, sustained lock | 0.07626 | 0.06696 |
| ABS Off, slowing under lock | 0.07408 | 0.05026 |
| Drop during lock | 2.9% | 24.9% |
| Front rolling / onset / slide | 0.00458 / 0.01587 / 0.05986 | 0.00458 / 0.01443 / 0.05746 |
| Rear rolling / onset / slide | 0.00458 / 0.01119 / 0.04734 | 0.00458 / 0.01144 / 0.04464 |
| Front / rear dominant slide frequency | 1,260 / 640 Hz | 1,190 / 620 Hz |

The fade is about 2.49 dB, up from 0.25 dB. The revised sustained lock is about 14.7 dB above the High ABS stop in the same window. Both stops end below 0.000001 RMS. These are digital signal levels. Perceived loudness also depends on the spectrum, engine sound, listening position and playback system.

Baseline stop (`builds/tests/tread-old-brake/grip_brake.json`) `20261214_201530_25048` and revised stop (`builds/tests/tread-final/grip_brake.json`) `20261214_202301_29888` have the same exported vehicle speed at all 308 telemetry samples. Mean worst-wheel braking slip is 99.44% with ABS Off and effectively zero with High ABS in both runs. Two telemetry rows differ in wheel data during initial settling and the onset of lock, outside the comparison windows. The old slow-braking level comes from its saved 16-bit WAV. The new regression check requires at least a 15% drop while still louder than coasting.

All five Unreal audio checks passed on the final build. The two cornering tests also checked tire mute, engine-only playback and stereo position. The hill shoulder produced 3.05 times the sample-to-sample difference RMS of the pavement. In the eight-second cockpit run the car traveled 191.07 m on both builds. The full mix stayed at 0.0989 RMS to four decimal places. The peak changed from 0.597 to 0.577.

Original corner and hill tests (`builds/tests/tread-original`) · Revised recordings and reports (`builds/tests/tread-final`)

The separate offscreen tire effects drive (`builds/tests/a938f4a1-149f-4d3e-93ab-b18b5ca789fa/tire_effects.json`) passed the surface and visual checks, including pavement, grass, the gravel shoulder, soil, snow and ice. Testing covered the Windows editor build. The shipping package and browser were unchanged.

## Follow-up for Racing Research

To tune against measured sound, compare synchronized fixed-gain recordings from a closed-course test with wheel speed, ground speed, brake torque, wheel load, steering and ABS state. Match dry pavement, tire, pressure, microphone position and approach speed. Compare time to audible onset, dominant frequencies and level across the slip bins above during a straight stop, then repeat in both directions on a constant-radius skidpad. Keep tire-only and cabin mixes separate.
