# Braking into a turn on soil and snow

On 14 December 2026, both rear wheels stopped during a Normal handbrake pull in the original Windows simulation. The rear tires still generated enough lateral force to limit rotation. The rear slip response only considered the lever and its release. With ABS off, a full pedal press slowed all four wheels but turned the 670 hp car less than coasting.

The first revision to [rear tire response](../unreal/CarSim/Source/CarSim/CarMovement.cpp) applied on loose courses with Dirt tires in Sport or Loose. With ABS off, the pedal contribution ramps in from 25% to 75% input and requires braking torque to exceed drive torque. Both brakes use each grounded rear wheel's measured longitudinal slip above 2.5 m/s. At full lock, the reduction in lateral force demand falls from 94% to 7% as the slip angle grows from 2° to 12°. An earlier trial kept the reduction high for too long and failed gravel recovery. This first revision left the torque settings, combined force limit, Stable calibration and paved venues unchanged.

## Firm handbrake on packed snow

The winter pad now changes the direction of the tire force when the handbrake has stopped a rear wheel. Previously, the rolling tire curve could still put most of the available force into resisting sideways motion. In [CarMovement.cpp](../unreal/CarSim/Source/CarSim/CarMovement.cpp), each locked tire now skids against its local motion, with more sideways resistance as the slide angle increases. Chaos still limits the combined force. The full lever torque holds the hub. This applies to all tire and balance settings on the winter pad, including ice patches with their existing lower grip.

The blend toward sliding friction drops from 100% to 37.5% between 2° and 12° of tire slip angle. During spin-up it drops from 20% to zero as longitudinal slip falls from 50% to 5%. It fades out below 2.5 m/s, reaching zero at 0.8 m/s. These are tuning assumptions. Directing all force against the slide throughout the hold produced a spin and failed the short-pull recovery test. No changes were made to drive distribution, suspension, general surface grip or pedal braking.

Run `.\platforms\windows\Test-Drive.ps1 -Packaged -ProTelemetry -Tests snow_handbrake,brake_turn,rear_lock` after rebuilding. The new test starts the 670 HP car at 18 m/s along +X on level packed snow. It uses the Snow & Ice suspension, Dirt tires, Sport balance, 58/42 bias, 32° steering and both assists off. The test holds ±0.30 steering through 1.15 s and compares a Firm pull from 0.35 to 1.15 s with coasting and a 0.45 s full pedal press. Each car must stay clear of the ice patches. The table averages mirrored turns with positive angles into the bend.

| Win64 Shipping measurement | Prior response | Revised |
| --- | ---: | ---: |
| Both rear wheels stopped after first solver lever input | 42 ms | 42 ms |
| Maximum rear wheel speed from 0.50 s through the hold | 0 rad/s | 0 rad/s |
| Heading minus travel direction just before release | 11.05° | 15.09° |
| Yaw rate just before release | 29.20°/s | 37.35°/s |
| Horizontal speed just before release | 15.61 m/s | 15.45 m/s |
| Peak rear tire slip angle through 2.25 s | 17.84° | 31.58° |
| Absolute yaw rate at 3 s | 1.58°/s | 6.78°/s |

The revised rear wheel angles stayed fixed during the lock check. Both front tires kept rolling. After lever pressure ended, the outside rear reached 95% of road speed in 0.75 s and the inside rear in 1.79 s. The longer slide means the car can still be rotating after release. Coasting and pedal runs agreed within 0.001° of heading and 0.001 m/s of forward speed across the 120 Hz traces.

The reference run used the previous force path in a temporary comparison build (`62894B95D75F`, `builds/tests/snow-firm/reference`). The revised run used `A3228CBC21F7`, batch `15868955-2333-471a-9552-859702aff1e4`, with the same cooked content from CarSim `24af1c6`. In Editor at 120 Hz the original physics failed the new test and the revised physics passed. The [known gravel recovery failure](../benchmarks/checkpoint-24af1c6.md) remained at 15.68°/s.

Racing Research `docs/chrono-vdrift-review.md` at `60afa02`, section 4, guided the mirrored controls. The reference work supplies no measured snow forces. For validation, repeat the 18 m/s turn with 0.30 s and 0.80 s holds on measured packed snow and ice. Record tread and ground velocities, per-wheel forces and loads, yaw rate and body slip through at least three seconds after release.

## Earlier matched Unreal runs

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
