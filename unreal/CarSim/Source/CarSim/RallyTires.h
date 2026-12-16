#pragma once
#include "WheelMath.h"

namespace RallyTires
{
    struct FBalance
    {
        float Bias, PowerBias, Recovery, Unwind;

        static FBalance From(float SteeringDeg, float RearAngleDeg, float Setting, bool Race,
                             float Disconnect, float Pedal)
        {
            using WheelMath::Ramp;
            const float Steer=Ramp(0.f,6.f,std::abs(SteeringDeg));
            const float Bias=Setting*(1.f-Disconnect)*Steer;
            const float Power=Bias*Ramp(.15f,.52f,Pedal);
            return {Bias,Power,Ramp(3.f+Power,9.f+3.f*Power,RearAngleDeg),
                !Race && Setting>0.f ? (1.f-Steer)*Ramp(2.f,7.f,RearAngleDeg) : 0.f};
        }

        // Wetness affects grip and response only on a hit. Keep the axle tuning
        // independent so a missing ray cannot change the opposite tire.
        void Apply(bool Front, bool Race, float& Grip, float& Response, bool Road=false) const
        {
            using WheelMath::Blend;
            if(Front) {
                Grip*=Blend(Race ? 1.09f : 1.045f,1.f,Recovery)+Bias*(.22f-.10f*Recovery);
                Grip*=1.f-.13f*Unwind;
                Response*=1.08f+.20f*Bias*(1.f-Recovery);
            } else {
                Response*=Blend((Road ? .92f : Race ? .58f : .85f)-.11f*PowerBias,1.04f,Recovery);
                Grip*=1.f+(Race ? .04f : .17f)*Recovery+.17f*Bias-.05f*PowerBias*(1.f-Recovery);
            }
        }
    };

    inline void WetContact(bool Winter, float Wet, float Forward, float& Grip, float& Response)
    {
        if(Winter) {
            Grip*=WheelMath::Blend(.66f,.16f,Wet);
            Response*=WheelMath::Blend(.78f,.28f,Wet);
        } else {
            Grip*=1.f-Wet*(.25f+.18f*WheelMath::Ramp(400.f,2200.f,std::abs(Forward)));
            Response*=1.f-.23f*Wet;
        }
    }

    struct FTread
    {
        float Lock=0.f;

        void Update(bool LeverOrRecovering, bool PedalEligible, float Service, float Slip, float Dt)
        {
            using namespace WheelMath;
            const float Pedal=PedalEligible ? Ramp(.25f,.75f,Service) : 0.f;
            const float Target=(LeverOrRecovering ? 1.f : Pedal)*Ramp(.12f,.88f,Slip);
            Lock=Follow(Lock,Target,Target>Lock ? .045f : .075f,Dt);
        }

        // Reduce lateral demand without changing the combined force cap.
        void Apply(bool Dirt, float AngleDeg, float& Curve, float& Stiffness) const
        {
            using namespace WheelMath;
            if(Dirt) {
                const float Loss=Blend(.94f,.07f,Ramp(2.f,12.f,AngleDeg));
                Curve*=1.f-Loss*Lock;
                Stiffness*=1.f-Loss*Lock;
            } else {
                Curve*=1.f-Lock*Blend(.47f,.07f,Ramp(4.f,13.f,AngleDeg));
                Stiffness*=1.f-Lock*Blend(.29f,.06f,Ramp(3.f,8.f,AngleDeg));
            }
        }
    };
}
