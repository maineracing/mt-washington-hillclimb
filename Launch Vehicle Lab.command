#!/bin/zsh
set -eu
TASK_ROOT="${0:A:h}"
ENGINE_ROOT="${UE_ENGINE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
EDITOR_BIN="$ENGINE_ROOT/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
CONTENT="$TASK_ROOT/unreal/CarSim/Content/VehicleLab"
if [[ ! -f "$CONTENT/Maps/TestPad.umap" || ! -f "$CONTENT/SK_Midnight.uasset" || ! -f "$CONTENT/HillClimb/MountWashington.umap" ]]; then
  print -u2 'Missing Vehicle Lab content. See platforms/macos/README.md before launching.'
  exit 1
fi
if [[ ! -x "$EDITOR_BIN" ]]; then
  print -u2 'Unreal Editor 5.8 was not found. Set UE_ENGINE_ROOT to the folder containing Engine.'
  exit 1
fi
PROJECT="$TASK_ROOT/unreal/CarSim/CarSim.uproject"
if [[ ! -f "$TASK_ROOT/unreal/CarSim/Binaries/Mac/libUnrealEditor-CarSim.dylib" ]]; then
  "$ENGINE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" CarSimEditor Mac Development \
    "$PROJECT" -WaitMutex -NoHotReloadFromIDE -NoUBA
fi
exec "$EDITOR_BIN" "$PROJECT" -game -windowed -ResX=1440 -ResY=900 -nosplash "$@"
