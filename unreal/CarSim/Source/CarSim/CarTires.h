#pragma once

#include "CoreMinimal.h"

enum class ECarTire : uint8 { Racing, Street, Dirt, Count };
enum class EDirtBalance : uint8 { Stable, Sport, Loose };

namespace CarTires
{
    inline const TCHAR* BalanceName(EDirtBalance Balance)
    {
        return Balance==EDirtBalance::Stable ? TEXT("Stable") :
            Balance==EDirtBalance::Loose ? TEXT("Loose") : TEXT("Sport");
    }

    inline const TCHAR* Name(ECarTire Type)
    {
        switch (Type) {
        case ECarTire::Street: return TEXT("Street");
        case ECarTire::Dirt: return TEXT("Dirt");
        default: return TEXT("Racing");
        }
    }

    inline const TCHAR* Description(ECarTire Type)
    {
        switch (Type) {
        case ECarTire::Street: return TEXT("Balanced grip on pavement and gravel.");
        case ECarTire::Dirt: return TEXT("Best on gravel and soil. Softer on pavement.");
        default: return TEXT("Sharp turn-in and best grip on pavement.");
        }
    }

    struct FContact
    {
        float Grip=1.f;      // Combined acceleration, braking and cornering limit
        float Response=1.f;  // Lateral force buildup with slip angle
    };

    // Relative to the original Racing tire on each physical material.
    inline FContact Contact(ECarTire Type, FName Material)
    {
        if (Type==ECarTire::Racing) return {};
        static const FName Gravel(TEXT("PM_LooseGravel")), Soil(TEXT("PM_OffRoad"));
        if (Type==ECarTire::Dirt) {
            if (Material==Gravel) return {1.45f,1.15f};
            if (Material==Soil) return {1.55f,1.22f};
            return {.75f,.62f};
        }
        return Material==Gravel || Material==Soil ? FContact{1.16f,1.05f} : FContact{.89f,.80f};
    }
}
