# macOS

Install Unreal Engine 5.8 and its compatible Xcode toolchain. Run these commands in the repository root. If needed, set `UE_ENGINE_ROOT` to your installation folder before running them.

```sh
export UE_ENGINE_ROOT="${UE_ENGINE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
"$UE_ENGINE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" \
  CarSimEditor Mac Development "$PWD/unreal/CarSim/CarSim.uproject" \
  -WaitMutex -NoHotReloadFromIDE -NoUBA
```

## Drive with local content

The public source tree omits the Unreal assets. If you have the matching content, place the entire `VehicleLab` folder under `unreal/CarSim/Content/`. Keep the original folder names, including `Maps/TestPad.umap` and `HillClimb/MountWashington.umap` inside `VehicleLab`.

Launch the garage or start a climb directly in the editor's game mode.

```sh
./Launch\ Vehicle\ Lab.command
./Drive\ Mount\ Washington.command
```

For a custom engine path, launch from the terminal where you set `UE_ENGINE_ROOT`.

## Packaged builds

Use `builds/macos/` for local packaging. Verify both maps, setup persistence, input and audio on a clean Mac without the editor. After distribution review, attach the tested package as `VehicleLab-<version>-macOS.zip` to the versioned release.
