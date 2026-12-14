#pragma once

#include "CarDriverAids.h"
#include "CarTires.h"

namespace CarPresets
{
    struct FSetup
    {
        const TCHAR* Name;
        const TCHAR* Description;
        ECarTire Tires;
        EDirtBalance Balance;
        float FrontBias,FrontRate,RearRate,Damping,Bump,Droop,Steer;
        FCarDriverAids Aids;
    };
    inline constexpr FSetup List[]={
        {TEXT("Circuit / Smooth Asphalt"),TEXT("Firm springs and short travel for fast corners"),
            ECarTire::Racing,EDirtBalance::Stable,68,75000,65000,.60f,7,10,28,{ECarAssist::High,ECarAssist::High}},
        {TEXT("Hill Climb / Rough Pavement"),TEXT("Extra travel over crests on Mount Washington"),
            ECarTire::Racing,EDirtBalance::Sport,65,55000,50000,.50f,10,14,32,{ECarAssist::High,ECarAssist::High}},
        {TEXT("Gravel Rally / Tight Turns"),TEXT("Long travel and quick turn-in for Mini Rally"),
            ECarTire::Dirt,EDirtBalance::Sport,60,45000,40000,.50f,13,17,35,{ECarAssist::Medium,ECarAssist::Medium}},
        {TEXT("Snow & Ice / Stable"),TEXT("Soft springs and full assists for the winter pad"),
            ECarTire::Dirt,EDirtBalance::Stable,58,40000,35000,.45f,12,16,32,{ECarAssist::High,ECarAssist::High}},
        {TEXT("Dirt Drift / Easy Rotation"),TEXT("More steering lock and traction control off"),
            ECarTire::Dirt,EDirtBalance::Loose,56,45000,55000,.45f,10,15,40,{ECarAssist::Off,ECarAssist::Low}},
        {TEXT("Rallycross / Jumps"),TEXT("Extra bump travel and damping for landings"),
            ECarTire::Dirt,EDirtBalance::Sport,62,60000,55000,.60f,16,18,34,{ECarAssist::Medium,ECarAssist::High}}
    };
    constexpr int32 Count=UE_ARRAY_COUNT(List);
}
