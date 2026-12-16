#pragma once
#include "WheelMath.h"

// Wheel order is FL, FR, RL, RR. Speeds in cm/s unless named otherwise.
namespace WheelDrive
{
    struct FTurbo
    {
        float LiftTime=0.f, Boost=0.f;

        float Step(float Rpm, float Pedal, bool Response, bool Shifting, float Dt, float Start=2600.f, float Full=5200.f)
        {
            using namespace WheelMath;
            const float Spool=Ramp(Start,Full,Rpm);
            float Demand=Spool*std::max(.75f,Ramp(.1f,.65f,Pedal));
            float Tau=Demand>Boost ? .12f : .32f;
            if(Response) {
                // Preserve shaft speed on brief lifts without driving the wheels during a cut.
                LiftTime=Pedal<.25f ? LiftTime+Dt : 0.f;
                const float Hold=1.f-Ramp(.10f,.50f,LiftTime);
                Demand=Spool*(.45f+.55f*Ramp(.12f,.72f,Pedal));
                if(Shifting) Demand=std::min(Demand,Boost);
                Tau=Demand>Boost ? Blend(.18f,.085f,Spool) : Blend(.30f,1.f,Hold);
            }
            Boost=Follow(Boost,Demand,Tau,Dt);
            return 1.f-.42f*std::max(0.f,Spool-Boost);
        }
    };

    // Reserve the previous substep's lateral demand before applying a launch cap.
    inline float AvailableDrive(float Grip, double Lateral)
    {
        const float Side=std::min(.98f*Grip,float(std::abs(Lateral)));
        return std::sqrt(std::max(0.f,Grip*Grip-Side*Side));
    }

    struct FCorner
    {
        float Slow=0.f, Response=0.f, DriveCap=0.f;

        void Update(float Left, float Right, float Brake, float Forward, int Gear, float RollingGain)
        {
            using namespace WheelMath;
            const float Transfer=std::abs(Left-Right)/std::max(1.f,Left+Right);
            const float Turn=Ramp(.10f,.45f,Transfer);
            Slow=(1.f-Ramp(.05f,.35f,Brake))*(1.f-Ramp(2000.f,3000.f,std::abs(Forward)));
            Response=Slow*Turn;
            DriveCap=1.065f+RollingGain*Ramp(900.f,1700.f,Forward)*(Gear==2 ? 1.f : Turn);
        }

        float Limit(int Gear, float Load, float Grip, double Lateral, float Radius) const
        {
            const float Drive=AvailableDrive(Grip,Lateral);
            const float Available=Gear==1 || Gear==2 ? std::min(Drive,DriveCap*Load) : Drive;
            return Available*Radius*.97f;
        }
    };

    inline float CouplingTarget(const float (&Limits)[4], bool Power)
    {
        const float Left=Limits[0]+Limits[2], Right=Limits[1]+Limits[3];
        const float Imbalance=std::abs(Left-Right)/std::max(1.f,Left+Right);
        return Power ? WheelMath::Ramp(.25f,.65f,Imbalance) : 0.f;
    }

    // Entry requires deliberate lock and power. Retain the wider exit window.
    inline bool Pivot(bool Turning, bool Power, int Gear, bool Airborne, float Lock,
                      float Throttle, float SpeedKmh, float Alignment)
    {
        return Power && Gear==1 && !Airborne && std::min(Lock,Throttle)>=(Turning ? .70f : .90f)
            && SpeedKmh<=(Turning ? 22.f : 11.f) && Alignment<=(Turning ? .98f : .10f);
    }

    inline float PadLock(float Kmh, float Steering, float Throttle)
    {
        using WheelMath::Ramp;
        return (1.f-Ramp(24.f,40.f,Kmh))*Ramp(.72f,.96f,std::abs(Steering))*Ramp(.76f,.98f,Throttle);
    }

    inline float Slide(float Prior, float Power, float SpinSpeed, bool Race, float Dt)
    {
        const float Target=Power*WheelMath::Ramp(4.f,55.f,SpinSpeed);
        const float Time=Target>Prior ? .07f : Race ? .085f : .30f;
        const float Next=WheelMath::Follow(Prior,Target,Time,Dt);
        return Target==0.f && Next<.001f ? 0.f : Next;
    }
}
