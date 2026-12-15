# Windows checkpoint · 14 December 2026

**One open failure.** After a Firm handbrake pull on Mini Rally gravel, the car was still rotating at 15.68°/s when the test required less than 12°/s. The previous package and this checkpoint gave the same result on all three matched attempts per build. The checkpoint retains the existing physics and acceptance criteria.

## Packaged results

| Suite | Result | Evidence |
|---|---:|---|
| [Physics](README.md) | 59 of 60 | All 37 facility CSVs matched the reference SHA-256 hashes. Only `rally_brake` failed. |
| [Default driving checks](../platforms/windows/README.md#automated-driving-tests) with Pro telemetry | 20 of 21 | Includes setup reload and the Lab brake turn. The same `rally_brake` check failed. |
| Offline audio | 6 of 6 | Front and rear slip, pavement stops, loose surfaces, hill shoulder and cockpit mix |
| Offscreen rendering | 2 of 2 | Menu and tire effects |
| Extracted ZIP | Passed | All 31 files matched the package. The top-level launcher passed the six-route venue test. |

These suites overlap. After the braking assertion stopped the first runs, the remaining cases were run separately. The physics runner now keeps collecting independent cases and reports a failing result at the end. Replaying the recorded reports through that check reproduced the single failure.

The 120 Hz sharp lane matched the 586-sample legacy reference in `9F0589F2` and the 587-sample v3 reference in `81305E0F`. The smooth 120 Hz rate study matched in `80B4C4AA`. Each climb covered 11,908 m in 339.185–339.186 s with zero recoveries. The geometry check passed all 29,775 probes. The [telemetry audit](../scripts/test_telemetry.mjs) verified 6,096 solver samples and 1,512 driver links per car across 24 brake turns.

The audio tests recorded eight 48 kHz stereo WAVs with a 120 Hz game clock. The front and rear slide tones measured 1,210 and 600 Hz. Lockup RMS fell from 0.06898 to 0.05050 as speed dropped. Rolling RMS was 0.03591 on gravel, 0.02370 on soil and 0.01418 on snow. The eight-second hill mix peaked at 0.460 of digital full scale. These are digital measurements. The package was not evaluated with a listening panel, a physical wheel or a second PC.

## Reproduce the braking failure

Run the [gravel turn](../unreal/CarSim/Source/CarSim/CarRallyBrakeTest.cpp) from the project root. For a side-by-side installation use the package directory containing `CarSim.exe`.

```powershell
.\platforms\windows\Test-Drive.ps1 -PackageDir .\builds\windows-24af1c6 -Tests rally_brake
```

Read `rally_brake.json` in the printed batch directory. With Dirt tires, the scripted driver enters at 14 m/s, steers at 0.57 for 0.72 s and pulls the lever from 0.32 to 0.62 s. At the first observation at or after 1.35 s, the Normal setting left 2.10°/s of yaw. Firm left 15.68°/s with a 47.60° heading change and 12.64° peak rear slip. Compare the previous Shipping executable `0B27322A` with the new `80AFD4B4`. This comparison does not identify which earlier change affected recovery.

For a follow-up, repeat the same steering and lever inputs with the original and current gravel profiles. Hold entry speed, tire choice, driver aids and starting surface state fixed. Record wheel loads, grip limits, rear slip and yaw rate from lever release through 2.1 s. Check the recovery curve before changing the brake or tire model.

## Build identity and source checks

CarSim `24af1c67e2f1279d6d50b68c1f58157b0a3212bb`, Unreal 5.8.4-58902052 Win64 Shipping, MSVC 14.44.35230 and Windows SDK 10.0.26100.0. BuildCookRun completed a full cook with zero cook errors or warnings. The staged data includes all eight files under `CarSim/Content/Data`. Relative to the original content manifest, the three summer terrain materials changed and the three generated Mini Rally assets were added, as [documented](../README.md#build-from-a-checkout).

| Artifact | SHA-256 |
|---|---|
| CarSim-Win64-Shipping.exe | `80afd4b4a58c1713ad51de3511f9e6430f25bd70cf185ac0bdd0f5c41f9775d0` |
| Mt-Washington-Hillclimb-24af1c6-Windows-x64.zip | `e950febaab9c6dfce4d70a6bcae5e03eefa66c30ac542820413643ca943b258a` |

The five MSVC C++17 tests passed, along with the browser driving suite, shared assets, venue builder, RallyKit conversion, stage importer, venue schema, telemetry and source-only Windows launcher checks. No macOS build or external solver was run.

Local batch prefixes under `builds/tests/` are `38430e8e` for physics, `04e75814` and `357179e0` for driving, `2fb0a4aa` for audio and `c0a94c56` for rendering. The remaining physics checks ran on the extracted ZIP under `checkpoint-1214/source/builds/tests/cdc19f5e…`. The previous build used `f1a21eae` and `checkpoint-1214/source/builds/tests/96e0af32…`. Only the summaries and reference digests belong in Git.
