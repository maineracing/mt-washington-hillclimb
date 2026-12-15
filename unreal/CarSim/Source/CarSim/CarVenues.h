#pragma once

#include "CoreMinimal.h"
#include "CarSharedAssets.h"

// A source selects a native geometry provider, never an action from a data file.
enum class ECarRouteSource { Circuit, Rally, Hill, Lab, Summer, Winter, RallyStage };
enum class ECarTopology { Loop, PointToPoint, Open };

struct FCarRoute
{
    FString Key, Name, Description, Summary;
    ECarRouteSource Source = ECarRouteSource::Lab;
    ECarTopology Topology = ECarTopology::Open;
    TArray<FString> Surfaces;
    double LengthM = 0; // Display estimate. Timing uses the actual spline or baked road.
    float TimingHalfWidthM = 0;
    FString Map;
    FString StageFile; // External stage pack, never an Unreal asset path.
    TArray<FVector2D> ControlPointsM;
    TArray<FCarProp> Objects;
    int32 SoilStartPct = 0, SoilEndPct = 0;

    bool SuggestDirt() const { return Source==ECarRouteSource::RallyStage || Surfaces.Contains(TEXT("soil")); }
};

class FCarVenueRegistry
{
public:
    static const FCarVenueRegistry& Get();
    static bool Parse(const FString& Json, FCarVenueRegistry& Out, FString& Error);

    const TArray<FCarRoute>& Routes() const { return Entries; }
    int32 IndexOf(const FString& Key) const;
    const FCarRoute& Base(ECarRouteSource Source) const;

private:
    TArray<FCarRoute> Entries;
    TMap<ECarRouteSource, int32> Defaults;
};
