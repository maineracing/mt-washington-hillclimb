#pragma once

#include "CoreMinimal.h"

enum class ECarAssist : uint8 { Off, Low, Medium, High, Auto };

// Auto is specific to traction control. Keep the original wheel configuration
// for each driving mode until the driver chooses an explicit level.
struct FCarDriverAids
{
    ECarAssist Traction = ECarAssist::Auto;
    ECarAssist ABS = ECarAssist::High;

    static const TCHAR* Label(ECarAssist Level)
    {
        static constexpr const TCHAR* Names[]={TEXT("Off"),TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Auto")};
        return int32(Level)<UE_ARRAY_COUNT(Names) ? Names[int32(Level)] : TEXT("Unknown");
    }

    float TorqueCut(bool Race) const
    {
        switch (Traction) {
            case ECarAssist::Off: return 0.f;
            case ECarAssist::Low: return .4f;
            case ECarAssist::Medium: return .75f;
            case ECarAssist::High: return 1.f;
            default: return Race ? 1.f : 0.f;
        }
    }
};
