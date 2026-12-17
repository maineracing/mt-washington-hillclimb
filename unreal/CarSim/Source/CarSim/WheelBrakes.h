#pragma once
#include "WheelMath.h"

namespace WheelBrakes
{
    // The adapter converts wheel torques to Chaos units. Never transfer more
    // than either axle's available range. Straight-line assist is separate.
    inline float Transfer(float Front, float Rear, float F, float R, float Gain, float Room, float Cap)
    {
        if(Front+Rear<1.f) return 0.f;
        const float Want=Gain*((F+R)*Front/(Front+Rear)-F);
        return std::max(0.f,std::min({Want,Room,Cap}));
    }

    inline float Assist(float Gain, float Brake, float Steering, float Forward)
    {
        using WheelMath::Ramp;
        return Gain*Ramp(.41f,.60f,Brake)*(1.f-Ramp(.10f,.50f,std::abs(Steering)))*Ramp(500.f,900.f,Forward);
    }

    struct FModulator
    {
        float Hold=0.f;

        // Native ABS can remain enabled when the supplemental modulator is idle.
        bool Begin(bool Enabled, float Service, bool EngineBrake, bool Contact, float Road,
                   float Brake, float Drive)
        {
            if(!Enabled || Service<=0.f || EngineBrake || !Contact || std::abs(Road)<150.f ||
                Brake<=std::abs(Drive)) {
                Hold=0.f;
                return false;
            }
            return true;
        }

        float Ease(float Brake, float Carried, float Dt)
        {
            Hold=std::max(0.f,Hold-Dt);
            return WheelMath::Blend(Brake,std::min(Carried,Brake),.12f);
        }

        bool Release(bool Clipping, float Road, float Slip, float Threshold)
        {
            if(!Clipping || std::abs(Road)<150.f || -Slip/Road<=Threshold) return false;
            Hold=.065f;
            return true;
        }

        // Limit recovery to tire torque and inertia. Never alter the chassis forces.
        static float RecoveryDelta(float Road, float Threshold, float Radius, float Recovery,
                                   float Before, float Solved)
        {
            if(!(Radius>0.f))return 0.f;
            const float Sign=WheelMath::Sign(Road);
            const float Target=(1.f-Threshold)*std::abs(Road)/Radius;
            const float Omega=std::min(Target,Sign*Before+Recovery);
            return Sign*std::max(0.f,Omega-Sign*Solved);
        }
    };

    struct FRearContact
    {
        float Omega=0.f, Brake=0.f, Drive=0.f;
        bool EngineBrake=false, Active=false;

        // Road drag restores tread speed on release. Drive supplies the difference
        // before it can propel the chassis.
        float SpinUp(float Gap, float Inertia, float Radius, float Dt, float Road)
        {
            if(!(Radius>0.f && Dt>0.f && Inertia>0.f))return 0.f;
            if(EngineBrake) Brake=0.f;
            return Gap*Inertia/(Radius*Dt)+Brake-WheelMath::Sign(Road)*Drive;
        }

        float Integrate(float RoadTorque, float Dt, float Inertia, bool Released, float Target) const
        {
            if(!(Inertia>0.f && Dt>0.f))return Omega;
            const float Free=Omega+(RoadTorque+Drive)*Dt/Inertia;
            // Brake torque can stop the hub, never reverse it.
            const float Next=WheelMath::Sign(Free)*std::max(0.f,std::abs(Free)-Brake*Dt/Inertia);
            return Released && (Target-Omega)*(Target-Next)<0.f ? Target : Next;
        }
    };
}
