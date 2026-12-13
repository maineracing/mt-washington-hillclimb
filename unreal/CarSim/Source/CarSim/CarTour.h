#pragma once

#include "CoreMinimal.h"

enum class ECarTourShot { Bodywork, Setup, Circuit, Acceleration, Cockpit, Corner, Debrief };

struct FCarTour
{
    bool Active = false;
    bool Capture = false;
    float Time = 0;
    float PeakKmh = 0;
    float DistanceM = 0;
    float TimeTo40 = -1;
    float PreviousKmh = 0;
    FVector LastPosition = FVector::ZeroVector;
    int32 Frames = 0;
    ECarTourShot Shot() const;
    float ShotFraction() const;
    const TCHAR* Title() const;
    static float Duration();
    static float DriveStart();
};
