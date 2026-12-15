# Braking into a turn on soil and snow

On 14 December 2026, both rear wheels stopped during a Normal handbrake pull in the original Windows simulation. The rear tires still generated enough lateral force to limit rotation. The rear slip response only considered the lever and its release. With ABS off, a full pedal press slowed all four wheels but turned the 670 hp car less than coasting.

The revised [rear tire response](../unreal/CarSim/Source/CarSim/CarMovement.cpp) applies on loose courses with Dirt tires in Sport or Loose. With ABS off, the pedal contribution ramps in from 25% to 75% input and requires braking torque to exceed drive torque. Both brakes use each grounded rear wheel's measured longitudinal slip above 2.5 m/s. At full lock, the reduction in lateral force demand falls from 94% to 7% as the slip angle grows from 2° to 12°. An earlier trial kept the reduction high for too long and failed gravel recovery. The torque settings, combined force limit, Stable calibration and paved venues retain their previous behavior.

## Matched Unreal runs

Run `./platforms/windows/Test-Drive.ps1 -Tests brake_turn,rally_brake,rally_balance,rear_lock,seasons` from PowerShell. Add `-Packaged` for the standard Windows package. The [turn test](../unreal/CarSim/Source/CarSim/CarRallyBrakeTest.cpp) starts at 14 m/s along +X. It commands ±0.46 steering for 0.85 s. At 0.35 s it either continues coasting, pulls the lever for 0.30 s or applies full pedal for 0.45 s. All four tires must stay on soil or its packed snow cover, clear of pools.

The table averages left and right turns, signed into the bend. Heading and direction of travel use the last sample before 1.15 s. Slip is the peak absolute rear tire angle through 2.25 s. Each pair shows the original and revised results in degrees.

| Car | Surface | Brake | Body heading | Travel direction | Rear slip |
| --- | --- | --- | ---: | ---: | ---: |
| 670 hp | Snow | Lever | 25.1 → 27.8 | 20.3 → 19.8 | 8.4 → 12.4 |
| 670 hp | Snow | Pedal | 14.7 → 23.5 | 14.7 → 18.6 | 2.5 → 8.4 |
| 670 hp | Soil | Lever | 20.9 → 29.5 | 20.9 → 26.4 | 3.9 → 8.3 |
| 670 hp | Soil | Pedal | 14.1 → 19.5 | 14.0 → 19.6 | 1.0 → 6.0 |
| Lab | Snow | Lever | 12.4 → 15.4 | 9.7 → 9.2 | 5.6 → 8.7 |
| Lab | Snow | Pedal | 12.4 → 15.4 | 9.2 → 8.7 | 5.5 → 9.4 |
| Lab | Soil | Lever | 16.8 → 20.3 | 14.6 → 14.5 | 4.3 → 8.4 |
| Lab | Soil | Pedal | 14.1 → 19.1 | 13.2 → 13.8 | 3.2 → 7.9 |

Both inputs must add at least 2.5° of heading and 4° of peak rear slip over the matched coast. Left and right must agree within 1° for both metrics. In the revised runs, yaw rate fell below 0.01°/s at 3 s. Greater rotation can still mean a wider path on snow.

## Evidence and limits

The working Racing Research review at `60afa02`, `docs/chrono-vdrift-review.md` section 4, guided the mirrored test and matched controls. The cited Chrono and VDrift work supplies no braking calibration. The [baseline](../configs/baseline_setup.json) uses Racing tires. These runs select Dirt, Sport, Auto bias and both aids off. The 1,120 kg mass, 58% front weight, 50 cm chassis-relative CG height and 1,500/1,000 Nm garage brake capacities are [assumptions](../configs/parameter_provenance.json). The 670 hp profile scales the rear capacity to 800 Nm before automatic proportioning. The lever bypasses rear ABS.

The comparison used the working tree at `c3b7b8c` with local changes, including the same suspension and tire contact model in both builds. Local reports are in `builds/tests/brake-turn-1214/baseline` and `verify`. The Windows Shipping executable SHA-256 prefixes are `6c30a3ddf99d` and `14c3b07f185a`. These are simulator measurements. For follow-up, Racing Research should repeat the same left and right inputs at 30, 50 and 70 km/h on measured soil and packed snow, recording wheel speed, steering, per-wheel load, brake torque, yaw rate, lateral acceleration and body sideslip through recovery.
