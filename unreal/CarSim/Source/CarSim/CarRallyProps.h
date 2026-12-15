#pragma once

#include "CoreMinimal.h"

class AActor;

namespace CarRallyProps
{
    // Local transform in centimetres. Only the two obstacle models have collision.
    bool Place(AActor* Owner, const FString& Id, const FTransform& Local, const FString& ModelHash);
}
