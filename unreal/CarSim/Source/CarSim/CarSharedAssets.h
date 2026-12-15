#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class UStaticMesh;
class AActor;

struct FCarProp
{
    FString Asset;
    FString ModelHash; // Set only by the local RallyKit overlay.
    double StationM=0, OffsetM=0, HeightM=0, YawDeg=0;
};

namespace CarSharedAssets
{
    bool ReadProps(const FJsonObject& Object, double LengthM, TArray<FCarProp>& Out, FString& Error,
        const TMap<FString,FString>* OptionalModels=nullptr);
    bool IsCone(const FString& Id);
    UStaticMesh* LoadMesh(const FString& Id);

    // Sample a pose at the object's foot in the owner's local centimetres.
    void Place(AActor* Owner, const TArray<FCarProp>& Props, double ActualLengthM,
        TFunctionRef<FTransform(double StationM, double OffsetM)> Sample);
}
