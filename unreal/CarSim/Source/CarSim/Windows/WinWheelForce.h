#pragma once

#include "CoreMinimal.h"

class ACarPawn;

struct FFrontAxle
{
    float Speed = 0;     // m/s
    float Load = 0;      // relative to half the static vehicle weight
    float Slip = 0;      // load-weighted degrees
    float Loose = 0;     // fraction of load carried on gravel or dirt
    float Travel = 0;    // right minus left suspension travel, normalized

    static FFrontAxle Read(const ACarPawn& Car);
};

// Normalized torque in steering coordinates. No hardware access.
struct FWheelForce
{
    static constexpr int32 MaxPercent = 100;
    float Update(const FFrontAxle& Front, float Turn, float Dt, int32 Percent);

private:
    float PreviousTurn = 0, PreviousTravel = 0, Phase = 0, Output = 0;
    bool Ready = false;
};
