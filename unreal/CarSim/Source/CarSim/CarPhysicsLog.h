#pragma once

#include "CoreMinimal.h"
#include "Containers/CircularQueue.h"

class ACarPawn;

// One producer in the tire solver and one consumer on the game thread.
// A physics vehicle owns its own queue, even while an old setup is retiring.
struct FCarPhysicsLog
{
    struct FCorner
    {
        float Tread, Road, Side, SlipDeg, TravelCm, LoadN, Fx, Fy, LimitN;
        float BrakeNm, DriveNm, SteerDeg, Mu;
        bool Contact, ABS, Clipped;
        const TCHAR* Surface;
        float RoadGrip, WearMm;
        bool TraceHit;
        float TraceTravelCm, PreBarN;
    };
    struct FSample
    {
        uint64 Step;
        double Time, Dt;
        int32 Marker, Gear, LeverLevel;
        FVector Position, Velocity, AngularDeg;
        FRotator Attitude;
        float Throttle, Brake, Steer, Lever, Rpm, Torque, Boost, Coupling, Disconnect;
        FCorner Wheels[4];
    };
    TAtomic<bool> Enabled{false};
    TAtomic<int32> Marker{0};
    TAtomic<uint32> Dropped{0};
    TCircularQueue<FSample> Samples{256};
    // Producer only. Count steps even when recording is switched off.
    double Clock=0.;
    uint64 Step=0;

    // Consumer only. Format rows and write files away from the physics thread.
    FSample Last{};
#if PLATFORM_WINDOWS
    TSharedPtr<struct FWheelForce> TestWheel;
#endif
    FString Buffer;
    bool HasLast=false;
    const TCHAR* Venue=TEXT("unknown");
    int32 Revision=0, Lap=0, Recoveries=0;
    bool Race=false;
    void Drain(ACarPawn& Car,bool Flush);
};
