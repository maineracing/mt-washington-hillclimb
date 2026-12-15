# Vehicle importer design proposal

RallyKit imports parked scenery. A driveable vehicle needs a separate versioned definition, a compatible rig, validated physics and a garage entry. The source GLB is an input to both workflows. A flattened scenery mesh loses the wheel pivots and node hierarchy needed for driving.

## Proposed vehicle package

Keep a vehicle's source art and calibration data in its own repository. Give each vehicle a stable ID and explicit revision. Reference shared tire, drivetrain and suspension definitions by ID and version. Keep optional packages data-only. The simulator owns the physics code.

| File | Authored inputs |
| --- | --- |
| `vehicle.json` | Identity, schema version, simulator compatibility, provenance, revisions, component references and supported setups |
| `body.glb`, `rig.json` | Body, independent wheel nodes, axle and steering pivots, cockpit, camera and light anchors, ground plane, visual variants and collision hulls |
| `chassis.json` | Loaded mass, sprung and unsprung mass, center of gravity, corner weights, inertia tensor, wheelbase and axle tracks |
| `suspension.json` | Per-corner rest positions, travel axes, compression and rebound travel, wheel rates or spring rates and motion ratios, damping, bump stops, anti-roll bars and alignment |
| `powertrain.json` | Torque versus RPM, idle and limiter, engine inertia, losses, gear ratios, final drive, shift behavior, driven axles, differential and torque split |
| `contact.json` | Tire dimensions and compound, load and slip response, surface behavior, brake torque, bias, steering limits and assists |
| `aero.json` | Drag area, lift or downforce versus speed and front/rear balance |
| `setups/`, `validation/` | Allowed tuning ranges, setup presets, measurements, assumed values, test conditions, target ranges and recorded results |

## Import pipeline

1. **Inspect the source model.** Preserve named nodes such as Wheel FL, FR, RL and RR, transforms and explicit extras. Normalize to metres with +X forward, +Y right, +Z up. For the driveable model, the nose points down the road. The roadside preview convention faces approaching traffic. Verify pivot locations, handedness, ground contact and independent suspension, steering and spin.
2. **Reconcile measurements.** Compare axle separation and rolling radii with the authored specification. The imported `rallykit.vsc-wrx-sti-199` carries a 2.65 m wheelbase and 0.337 m tire radius. These are model measurements. The GLB alone cannot establish mass distribution, spring rates or torque. Mark values as measured, sourced or estimated and preserve units and provenance per component.
3. **Compile a physics definition.** Use SI units in source files. Convert at one adapter into [the pawn configuration](../unreal/CarSim/Source/CarSim/CarLab.h), [Chaos wheel settings](../unreal/CarSim/Source/CarSim/CarLab.cpp) and [movement model](../unreal/CarSim/Source/CarSim/CarMovement.cpp). Map existing fields first. The current spring-rate conversion and centimetre travel settings need regression tests. Explicitly flag unsupported features. Keep complex curves out of the initial implementation until the runtime can apply them.
4. **Separate tuning from the vehicle baseline.** A garage setup overrides allowed values within declared bounds. Keep personalized controls outside the vehicle package. Scope setups to compatible vehicle revisions. Include the physics revision and effective setup in record and ghost compatibility checks. Cosmetic swaps should preserve records.
5. **Qualify before driving.** Require a valid four-wheel rig, plausible mass and inertia, aligned contact patches, correct wheel axes, supported tires, ordered torque curves and valid gears. Keep incomplete models available as display assets. Compare ride height, static corner loads, bump response, acceleration, braking, steady-state cornering and loose-surface behavior against documented test targets.

## First milestone

Export the existing simulator car's known configuration and load it back through the proposed adapter. Compare the garage, skidpad, braking, differential, tire response and hill tests before introducing a second car. Then use a single four-wheel RallyKit model as a rigging pilot with a separately authored calibration. Keep the tractor and trailer outside that first scope.
