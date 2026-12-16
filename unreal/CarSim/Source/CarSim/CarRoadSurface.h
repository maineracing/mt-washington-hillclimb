#pragma once
#include "CoreMinimal.h"

// Share identity and log vocabulary. Grip, sound, particles and wheel forces
// intentionally consume different contact inputs and wetness ranges.
namespace CarRoadSurface
{
    inline constexpr TCHAR GravelPath[]=TEXT("/Game/VehicleLab/HillClimb/PM_LooseGravel.PM_LooseGravel");
    inline constexpr TCHAR SoilPath[]=TEXT("/Game/VehicleLab/HillClimb/PM_OffRoad.PM_OffRoad");
    inline FName Gravel(){static const FName Name(TEXT("PM_LooseGravel"));return Name;}
    inline FName Soil(){static const FName Name(TEXT("PM_OffRoad"));return Name;}

    inline const TCHAR* Label(FName Material)
    {
        if(Material==Gravel())return TEXT("gravel");
        if(Material==Soil())return TEXT("soil");
        return Material.IsNone()?TEXT("unknown"):TEXT("paved");
    }

    inline const TCHAR* PadLabel(float Wet,bool Winter,const TCHAR* Dry)
    {
        if(Winter)return Wet>.5f?TEXT("ice"):TEXT("snow");
        return Wet>.5f?TEXT("water"):Dry;
    }
}
