#pragma once
#include <algorithm>
#include <cmath>

// Scalar operations for the engine-independent per-step models.
namespace WheelMath
{
    inline float Ramp(float Low, float High, float X)
    {
        if (!(High>Low)) return X>=Low ? 1.f : 0.f;
        const float T=std::clamp((X-Low)/(High-Low),0.f,1.f);
        return T*T*(3.f-2.f*T);
    }

    inline float Blend(float A, float B, float Alpha) { return A+Alpha*(B-A); }

    inline float Follow(float Current, float Target, float Seconds, float Dt)
    {
        if (!(Dt>0.f)) return Current;
        if (!(Seconds>0.f)) return Target;
        return Blend(Current,Target,1.f-std::exp(-Dt/Seconds));
    }

    inline float Sign(float X) { return X>0.f ? 1.f : X<0.f ? -1.f : 0.f; }
}
