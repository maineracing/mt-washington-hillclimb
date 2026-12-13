# macOS

## Play on Apple silicon

Download the **macOS-arm64** ZIP from [the release](https://github.com/maineracing/mt-washington-hillclimb/releases/tag/v0.24.0). Extract it and open **Mt Washington Hillclimb.app**. Read `Start Here.txt` and the included terms. Choose **Mount Washington** in the garage or press **F5**. The app is locally signed and unnotarized, so macOS may block it.

## Build from the project

Download and extract the **Unreal-5.8** ZIP from the same release. It includes the complete game content. Install Unreal Engine 5.8 and a compatible Xcode toolchain. Double-click **Drive Mount Washington.command** in the extracted folder to build the missing module and start the climb.

To build manually, run these commands in the project root. Set `UE_ENGINE_ROOT` to your installation folder if needed.

```sh
export UE_ENGINE_ROOT="${UE_ENGINE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
"$UE_ENGINE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" \
  CarSimEditor Mac Development "$PWD/unreal/CarSim/CarSim.uproject" \
  -WaitMutex -NoHotReloadFromIDE -NoUBA
```

Launch the garage or start a climb directly in the editor's game mode.

```sh
./Launch\ Vehicle\ Lab.command
./Drive\ Mount\ Washington.command
```

For a custom engine path, launch from the terminal where you set `UE_ENGINE_ROOT`. If you see a missing content error, check that you extracted the full project ZIP and that `unreal/CarSim/Content/VehicleLab/` is present.
