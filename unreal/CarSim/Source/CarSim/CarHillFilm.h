#pragma once
#include "CoreMinimal.h"

// Command-line only, one replay per offscreen game process.
struct FCarHillFilm
{
    static bool Enabled()
    {
        static const bool Active = FParse::Param(FCommandLine::Get(),TEXT("HillFilm"));
        return Active;
    }
    static void Tick(class ACarPawn& Car);
    static void Camera(struct FMinimalViewInfo& View);
    static bool Sound(const FString& Directory);
};
