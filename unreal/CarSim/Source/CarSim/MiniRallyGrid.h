#pragma once

#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace MiniRallyGrid
{
    constexpr int Stride=16;
    constexpr double SpacingM=.32;
    constexpr double BucketM=8.;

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
    inline int Nearest(int Rows, const Metric& SquaredDistance, const std::vector<int>* Candidates=nullptr)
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
            if (Candidates) for (int I:*Candidates) Try(I);
            // Omitted coarse rows are at least one whole bucket away.
            // If there is no closer winner, restart in original order.
            if (Distance>=BucketM*BucketM) {
                Distance=1.e12;
                Best=0;
                for (int I=0; I<N; I+=Stride) Try(I);
            }
            const int Near=Best;
            for (int I=Near-Stride; I<=Near+Stride; ++I)
                Try(I<0 ? I+N : I>=N ? I-N : I);
        }
        return Distance<=6.5*6.5 ? Best : -1;
    }

    // Built once in local metres. Each bucket includes its eight neighbours,
    // in ascending row order even where non-adjacent legs cross. Readers need
    // no shared last-position state or special handling after a car reset.
    class FIndex
    {
        int Rows=0;
        std::unordered_map<std::uint64_t,std::vector<int>> Buckets;

        static bool InRange(double X,double Y)
        {
            return std::abs(X)<1.e9 && std::abs(Y)<1.e9;
        }
        static int Cell(double M) { return static_cast<int>(std::floor(M/BucketM)); }
        static std::uint64_t Key(int X,int Y)
        {
            return (std::uint64_t(std::uint32_t(X))<<32) | std::uint32_t(Y);
        }
    public:
        template<class Position>
        void Build(int Count,const Position& Center)
        {
            Rows=Count;
            Buckets.clear();
            if (Rows<=Stride) return;
            for (int I=0; I<Rows-1; I+=Stride) {
                const auto P=Center(I);
                if (!InRange(P.X,P.Y)) { Buckets.clear(); return; }
                const int X=Cell(P.X),Y=Cell(P.Y);
                for (int A=X-1; A<=X+1; ++A)
                    for (int B=Y-1; B<=Y+1; ++B) Buckets[Key(A,B)].push_back(I);
            }
        }

        template<class Metric>
        int Find(double X,double Y,const Metric& SquaredDistance) const
        {
            if (InRange(X,Y)) {
                const auto It=Buckets.find(Key(Cell(X),Cell(Y)));
                if (It!=Buckets.end()) return Nearest(Rows,SquaredDistance,&It->second);
            }
            return Nearest(Rows,SquaredDistance);
        }
    };
}
