#pragma once

#include "WinWheel.h"

// Keep Windows SDK types private to the DirectInput translation unit.
struct FWinWheelDevices
{
    struct FDevice { FString Id, Name; bool Preferred, G920; };
    TArray<FDevice> List;
    FWinWheelDevices();
    ~FWinWheelDevices();
    bool Enumerate();
    void Release();
    bool IsG920(const FString& Id) const;
    bool Read(const FString& WheelId, const FString& PedalId, FWheelSample& Result, bool RequestForce);
    bool ForceReady() const;
    EWheelForceResult SetForce(float Torque);

private:
    struct FNative;
    TUniquePtr<FNative> Native;
};
