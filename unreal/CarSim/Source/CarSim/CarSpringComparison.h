#pragma once
#include "CoreMinimal.h"

struct FSpringPoint
{
    float TrackM=0, LoadN=0, CompressionCm=0, SpeedKmh=0;
};

struct FSpringPass
{
    TArray<FSpringPoint> Points;
    float TurnInM=-1;
    FSpringPoint At(float DistanceM) const;
};

struct FSpringComparison
{
    FSpringPass Passes[2];
    bool Active=false, Finished=false, Capture=false;
    int32 Pass=0, CaptureTick=0, Frames=0;
    float PriorRate=0, TrackM=0, Elapsed=0;
    FString Csv;
    static constexpr float Rates[2]={50000.f,75000.f};
    // Distances along the handling circuit spline from its start line.
    static constexpr float CaptureStartM=160, ApexM=375.66f, FinishM=407;
};
