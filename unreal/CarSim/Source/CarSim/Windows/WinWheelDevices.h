#pragma once

#include "WinWheel.h"

// Keep Windows SDK types private to the DirectInput translation unit.
struct FWinWheelDevices
{
    struct FDevice { FString Id, Name; bool Preferred; };
    TArray<FDevice> List;
    FWinWheelDevices();
    ~FWinWheelDevices();
    bool Enumerate();
    void Release();
    bool Read(const FString& WheelId, const FString& PedalId, FWheelSample& Result);

private:
    struct FNative;
    TUniquePtr<FNative> Native;
};
