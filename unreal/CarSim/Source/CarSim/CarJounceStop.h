#pragma once

#include <algorithm>

// Reduced model of a progressive compression stop and the remaining compliance
// of the tire and mounts. Same units as the direct Chaos wheel spring (cm,
// seconds, kg cm/s²). Positive gap is travel remaining before full bump.
namespace CarJounce
{
    constexpr float StrokeCm = 5.f;
    constexpr float RateFactor = 4.f;
    constexpr float DampingFactor = 1.f;
    constexpr float FastKneeMS = 1.75f;
    constexpr float FastSlopeIncrement = .8f;

    // Compression-only hydraulic resistance. Retain the original low-speed
    // and digressive branches and add slope continuously at high shaft speed.
    inline float ExtraSpeed(float SpeedCmS)
    {
        return FastSlopeIncrement*std::max(0.f, SpeedCmS-100.f*FastKneeMS);
    }

    // Integral of the engagement fraction. Tangent stiffness rises linearly
    // over the rubber stroke, then stays finite as the tire takes the load.
    inline float Deflection(float Gap, float Stroke)
    {
        const float Into = Stroke - Gap;
        if (Into <= 0.f || Stroke <= 0.f) return 0.f;
        return Gap >= 0.f ? .5f*Into*Into/Stroke : Into-.5f*Stroke;
    }

    struct FStop
    {
        float Previous = 0.f;

        float Force(float Gap, float TotalTravel, float Rate, float Damping, float Dt, bool HasHistory)
        {
            // Keep the engagement clear of full droop on short setups.
            const float Current = Deflection(Gap, std::min(StrokeCm, TotalTravel*.25f));
            const float Change = HasHistory ? Current-Previous : 0.f;
            Previous = Current;
            if (Current <= 0.f || Dt <= 0.f) return 0.f;
            // Difference of integrated travel gives the average engagement
            // during this step, even when it crosses the start of the stop.
            const float Elastic = RateFactor*Rate*Current;
            const float Viscous = DampingFactor*Damping*Change/Dt;
            return std::max(0.f, Elastic+Viscous);
        }
    };
}
