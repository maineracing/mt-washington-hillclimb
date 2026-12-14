#pragma once

#include "CoreMinimal.h"

class ACarPawn;

struct FWheelForceInput
{
    struct FTire
    {
        bool Grounded = false;
        float Roughness = 0;
        float Travel = 0; // normalized compression
    };
    float Speed = 0;     // m/s
    float Load = 0;      // front load relative to half the static vehicle weight
    float Slip = 0;      // front load-weighted degrees
    float Loose = 0;     // fraction of front load carried on gravel or dirt
    FTire Tires[4]{};    // FL, FR, RL, RR

    static FWheelForceInput Read(const ACarPawn& Car);
};

struct FWheelFeel
{
    int32 Weight = 100;
    int32 Road = 60;
    bool Valid() const { return Weight>=100 && Weight<=200 && Road>=0 && Road<=100; }
};

// Normalized torque in steering coordinates. No hardware access.
struct FWheelForce
{
    static constexpr int32 MaxPercent = 100;
    float Update(const FWheelForceInput& Input, float Turn, float Dt, int32 Percent, FWheelFeel Feel={});

private:
    float RoadForce(const FWheelForceInput& Input, float Dt);
    FWheelForceInput::FTire Previous[4]{};
    float PreviousTurn = 0, Output = 0, RoadOutput = 0;
    float Phase = 0, GrainPhase = 0, Hit = 0, HitAge = 0;
    bool Ready = false;
};
