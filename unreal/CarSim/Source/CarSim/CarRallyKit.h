#pragma once

#include "CoreMinimal.h"

struct FCarRoute;
struct FProcMeshSection;

namespace CarRallyKit
{
    bool ReadModels(TMap<FString,FString>& Models);
    bool AppendPlacements(TArray<FCarRoute>& Routes);
    bool LoadSection(const FString& Hash, FProcMeshSection& Section);
}
