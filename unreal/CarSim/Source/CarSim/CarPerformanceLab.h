#pragma once

#include "CoreMinimal.h"

// One unattended game process per measurement. The game thread owns the
// samples. The physics thread publishes only an aggregate cycle counter.
struct FCarPerformanceLab
{
    static void AddVehicleCycles(uint64 Cycles);
    static void AddTelemetryTime(double Seconds);
    void Sample(class ACarPawn& Car);
    void Save() const;
    int32 Tick=0;
    double TargetM=300.;
private:
    struct FFrame
    {
        double Wall,Game,Render,GPU,Vehicle,Telemetry;
    };
    TArray<FFrame> Frames;
    TSharedPtr<class FJsonObject> Info;
    double Last=0;
    uint64 PeakBytes=0;
};
