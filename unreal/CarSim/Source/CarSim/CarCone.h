#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "CarCone.generated.h"

// A light, weighted-base course marker. Physics-only collision keeps the
// suspension raycasts on the road even when a cone rolls under a tire.
UCLASS(Transient)
class UCarCone : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    FVector Home;
    static void Place(AActor* Site,const FVector& Foot,FColor Color);
    static void PrepareFacility(UWorld* World);
    static void ResetCourse(UWorld* World);
};
