#pragma once

#include "CoreMinimal.h"

struct FCarRoute;
class UWorld;
class ACarHillCourse;

namespace CarRallyStage
{
    void Discover(TArray<FCarRoute>& Routes);
    ACarHillCourse* Spawn(UWorld* World,const FCarRoute& Route);
}
