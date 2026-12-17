#pragma once

#include <algorithm>
#include <cmath>

// Cosmetic response to one Chaos contact. Speeds are in m/s, forces in N.
namespace TireResponse
{
    struct FContact
    {
        float Load, Speed, Slip, Lateral, AngleDeg;
        bool Driven, Braking, Loose;
    };

    struct FOutput
    {
        float Rubber=0, Smoke=0, Dirt=0;
    };

    inline float Ramp(float Low, float High, float Value)
    {
        if (!(High>Low)) return Value>=Low ? 1.f : 0.f;
        const float X=std::clamp((Value-Low)/(High-Low),0.f,1.f);
        return X*X*(3.f-2.f*X);
    }

    struct FResponse
    {
        float Heat=0;

        FOutput Update(const FContact& C, float Dt)
        {
            FOutput Out;
            // Ignore unloaded wheels. Let the outside tire leave a stronger trace.
            const float Load=.25f*Ramp(100,800,C.Load)+.75f*Ramp(100,3500,C.Load);
            if (Load<=0 || C.Loose) {
                Heat=0;
                const float Churn=std::max(std::abs(C.Slip),C.Lateral);
                Out.Dirt=Load*std::min(1.f,.72f*Ramp(2,17,C.Speed)+.6f*Ramp(.5f,4,Churn));
                return Out;
            }

            // Positive slip means excess tread speed along the direction of travel.
            // At low road speed a burnout can have high slip ratio but modest m/s.
            const float Ratio=C.Slip/std::max(1.f,C.Speed);
            const float Spin=C.Driven ? Ramp(.35f,1.25f,C.Slip)*Ramp(.09f,.38f,Ratio) : 0.f;
            const float Lock=C.Braking ? Ramp(1,4,-C.Slip)*Ramp(.15f,.65f,-Ratio) : 0.f;
            const float Scrub=Ramp(4.5f,8.5f,C.AngleDeg)*Ramp(1.25f,3.2f,C.Lateral);
            Out.Rubber=Load*std::max({.72f*Spin,.69f*Lock,.49f*Scrub});

            // A brief ABS pulse or turn-in can deposit rubber without a visible puff.
            // This short memory of work at the patch is visual only.
            const float Work=Load*std::max({Spin,Lock*Ramp(3,13,-C.Slip),Scrub*Ramp(3,9,C.Lateral)});
            Heat+=(Work-Heat)*(1.f-std::exp(-Dt/(Work>Heat ? .32f : .55f)));
            Out.Smoke=Work*Ramp(.22f,.72f,Heat);
            return Out;
        }
    };
}
