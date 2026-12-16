#pragma once

#include <cmath>

namespace MiniRallyGrid
{
    constexpr int Stride=16;
    constexpr double SpacingM=.32;

    inline int Steps(double LengthM)
    {
        // The coarse search needs one stride. Also bound allocation and all
        // row/column products before converting the spline length to an int.
        if (!std::isfinite(LengthM) || LengthM<Stride*SpacingM || LengthM>100000.) return 0;
        return static_cast<int>(std::ceil(LengthM/SpacingM));
    }

    // The closing row duplicates row zero. Keep the original candidate order
    // and tie breaking for production grids. Small grids need no refinement.
    template<class Metric>
    inline int Nearest(int Rows, const Metric& SquaredDistance)
    {
        if (Rows<2) return -1;
        const int N=Rows-1;
        int Best=0;
        double Distance=1.e12;
        const auto Try=[&](int I) {
            const double D=SquaredDistance(I);
            if (D<Distance) { Distance=D; Best=I; }
        };
        if (N<Stride) {
            for (int I=0; I<N; ++I) Try(I);
        } else {
            for (int I=0; I<N; I+=Stride) Try(I);
            const int Near=Best;
            for (int I=Near-Stride; I<=Near+Stride; ++I) Try((I+N)%N);
        }
        return Distance<=6.5*6.5 ? Best : -1;
    }
}
