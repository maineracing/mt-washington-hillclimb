#pragma once

#include <algorithm>
#include <cmath>

// Distances are in cm along parallel suspension rays. The wheel rolls in the
// local fore/aft plane. The center ray remains authoritative for ground contact.
namespace TireContact
{
    struct FRoad
    {
        float Depth = 0.f;
        float Gradient = 0.f; // derivative of ray depth along wheel forward
        bool Valid = false;
    };

    inline float ArcRise(float Radius, float Offset)
    {
        return Radius - std::sqrt(Radius*Radius - Offset*Offset);
    }

    // Calculate the clearance to the circular tread over a road segment.
    // Search inward from a raised sample when the end normals disagree with
    // the chord. Otherwise a curb becomes a ramp as long as the probe spacing.
    template<class FProbe>
    void Segment(float Radius, float A, FRoad Near, float B, FRoad Far,
                 const FProbe& Probe, float& Best, int& Remaining)
    {
        if (!Far.Valid || Far.Depth >= Near.Depth || Far.Depth + ArcRise(Radius,A) >= Best) return;
        const float Delta = Far.Depth - Near.Depth;
        const float Predicted = .5f * (Near.Gradient + Far.Gradient) * (B-A);
        if (Remaining && std::abs(Delta-Predicted) > .05f) {
            --Remaining;
            const float M = .5f*(A+B);
            const FRoad Mid = Probe(M);
            if (!Mid.Valid) return;
            Segment(Radius,A,Near,M,Mid,Probe,Best,Remaining);
            Segment(Radius,M,Mid,B,Far,Probe,Best,Remaining);
            return;
        }
        // Minimum of line depth + R - sqrt(R²-x²), clipped to the segment.
        const float Slope = Delta/(B-A);
        const float X = std::clamp(-Radius*Slope/std::sqrt(1.f+Slope*Slope),
                                   std::min(A,B),std::max(A,B));
        Best = std::min(Best, Near.Depth + (X-A)*Slope + ArcRise(Radius,X));
    }

    template<class FProbe>
    float RollingDepth(float Radius, FRoad Center, const FProbe& Probe)
    {
        if (!Center.Valid || Radius <= 0.f) return Center.Depth;
        float Best = Center.Depth;
        for (const float Side : {-1.f,1.f}) {
            const float X = Side*.35f*Radius;
            const FRoad Mid = Probe(X);
            if (!Mid.Valid) continue;
            // Share the search budget across both intervals on rough meshes.
            int Remaining = 10;
            Segment(Radius,0.f,Center,X,Mid,Probe,Best,Remaining);
            Segment(Radius,X,Mid,2.f*X,Probe(2.f*X),Probe,Best,Remaining);
        }
        return Best;
    }

    // A direct, massless wheel can unload, but it cannot pull the body down.
    // Chaos calculates k*x + c*(x-previous)/dt and stores x for the next step.
    // Bound the input to this step's damper before the chassis force is applied.
    inline float LimitRebound(float X, float Previous, float Rate, float Damping, float Dt)
    {
        if (Previous <= X || Damping <= 0.f || Dt <= 0.f) return Previous;
        return std::min(Previous, X + X*Rate*Dt/Damping);
    }

    // Estimated Lab damper. The setup damping ratio determines the
    // low-speed coefficient. Slopes below multiply only the excess shaft speed.
    struct FLabDamper
    {
        static constexpr float KneeMS = .12f;
        static constexpr float RearExtensionSlope = 2.f;
        static constexpr float ReliefMS = .50f;
        static constexpr float ReliefSlope = .25f;

        // Hold back the initial rise while the front is loaded, then open
        // the bypass earlier as the spring extends. Soften rear compression
        // to reduce the pitch reversal when the rear axle reaches the bump.
        float FrontBumpSlope = .68f;
        float RearBumpSlope = .15f;
        float FrontExtensionSlope = 2.4f;
        float FrontReliefRatio = .375f;
        enum class EVersion { V1, V2, V3 };
        EVersion Version = EVersion::V3;

        static constexpr FLabDamper PreviousCurve(bool FixedRelief)
        {
            return {.70f, .25f, 2.f, FixedRelief ? 0.f : .45f, FixedRelief ? EVersion::V1 : EVersion::V2};
        }

        float PreviousForStep(float X, float Previous, float Rate, float Damping, float Dt, bool Front) const
        {
            if (Dt <= 0.f || Damping <= 0.f) return Previous;
            // Use the step's distance in cm so the transition stays at the
            // same piston speed at every solver rate. Positive is compression.
            const float Delta = X - Previous;
            const float Knee = KneeMS * 100.f * Dt;
            if (Delta > Knee) {
                const float Slope = Front ? FrontBumpSlope : RearBumpSlope;
                return Previous + (1.f - Slope) * (Delta - Knee);
            }
            if (Delta < -Knee) {
                // Rebound controls body motion. Above the relief speed, let
                // the wheel extend rapidly without a large extra force.
                float Relief = ReliefMS * 100.f * Dt;
                if (Front && FrontReliefRatio > 0.f) {
                    // At light spring loads, open the front bypass earlier.
                    // k*x/c is a speed in cm/s. Move the change of slope,
                    // leaving the low-speed response and zero-load limit intact.
                    const float Speed = FrontReliefRatio * Rate * X / Damping;
                    Relief = std::clamp(Speed * Dt, Knee, Relief);
                }
                const float Mid = std::min(-Delta, Relief) - Knee;
                const float Fast = std::max(0.f, -Delta - Relief);
                const float Slope = Front ? FrontExtensionSlope : RearExtensionSlope;
                Previous = X + Knee + Slope * Mid + ReliefSlope * Fast;
            }
            return LimitRebound(X, Previous, Rate, Damping, Dt);
        }
    };
}
