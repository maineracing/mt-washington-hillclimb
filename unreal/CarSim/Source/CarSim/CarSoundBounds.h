#pragma once

#include <cmath>
#include <cstddef>

namespace CarSound
{
    // Reject invalid film input before opening (and potentially replacing) the stems.
    // Reserve headroom above the 9,500 rpm car. NoteSweep uses shift and redline RPM in the final two slots.
    inline bool ValidFrame(const float* Row, bool NoteSweep=false)
    {
        for (int I=0; I<5; ++I)
            if (!std::isfinite(Row[I]) || Row[I]<0.f || Row[I]>(I==0 || (NoteSweep && I>=3) ? 20000.f : 1.f)) return false;
        return true;
    }

    inline float SampleRate(float Rate)
    {
        return std::isfinite(Rate) && Rate>=8000.f && Rate<=384000.f ? Rate : 48000.f;
    }

    // The final table entry repeats the first. Never convert an untrusted float
    // to an index before establishing that it is finite and in range.
    template<std::size_t N>
    inline float Lookup(const float (&Table)[N], float Phase)
    {
        static_assert(N>1);
        if (!std::isfinite(Phase)) return 0.f;
        if (Phase<0.f || Phase>=1.f) Phase-=std::floor(Phase);
        const float Position=Phase*float(N-1);
        if (!(Position>=0.f && Position<float(N-1))) return Table[0];
        const auto Index=static_cast<std::size_t>(Position);
        return Table[Index]+(Position-float(Index))*(Table[Index+1]-Table[Index]);
    }
}
