#pragma once
#include "CoreMinimal.h"

// Only the active road configuration crosses into the physics thread.
// Dynamics Pad keeps the Lab drivetrain even with a road car selected.
enum class ERoadCar : uint8 { Midnight, Rally, Street };

namespace RoadCars
{
    inline const TCHAR* Name(ERoadCar Car)
    {
        return Car==ERoadCar::Street ? TEXT("Street 271") :
               Car==ERoadCar::Rally ? TEXT("Rally 360") : TEXT("670 HP");
    }

    inline const TCHAR* Key(ERoadCar Car)
    {
        return Car==ERoadCar::Street ? TEXT("street271") :
               Car==ERoadCar::Rally ? TEXT("rally360") : TEXT("midnight26");
    }

    // Crank ratings. These correspond to knots in Chaos' 20-interval
    // normalized torque graph. The Street plateau and 5600 rpm are source anchors.
    struct FMotor
    {
        float PeakNm, LimitRPM, IdleRPM, LaunchRPM, SpoolStart, SpoolFull;
        float PedalMid, UpRPM, DownRPM, ShiftSeconds, FinalDrive;
        float Gear[6];
        float Torque[21];
    };
    inline constexpr FMotor Street={
        349.8f,6200,850,2850,1000,2000,
        .45f,5860,2200,.24f,4.111f,
        {3.455f,1.947f,1.367f,1.029f,.825f,.667f},
        {100,116,143,177,222,277,349.8f,349.8f,349.8f,349.8f,349.8f,
         349.8f,349.8f,349.8f,349.8f,349.8f,349.8f,349.8f,345.5f,323,295}
    };
    inline constexpr FMotor Rally={
        460,7500,1150,3900,1550,3400,
        .46f,6800,3400,.11f,4.35f,
        {3.05f,2.12f,1.61f,1.29f,1.08f,.93f},
        {115,135,165,195,230,270,320,370,420,450,460,460,460,460,455,448,427.25f,399,369,340,300}
    };

    inline const FMotor* Motor(ERoadCar Car)
    {
        return Car==ERoadCar::Street ? &Street : Car==ERoadCar::Rally ? &Rally : nullptr;
    }
}
