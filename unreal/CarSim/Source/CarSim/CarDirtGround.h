#pragma once

#include "CoreMinimal.h"

// Layout coordinates in metres from the pad centre. The same shorelines
// drive the visual water, individual tire contacts and the driver's map.
namespace DirtGround
{
    inline const FVector Origin(-300000,0,2000);
    constexpr double SnowCm=5.08;
    constexpr double JumpY=-38.,LipX=96.,Rise=2.4;
    constexpr int LandingEnd=42;
    inline double JumpHeight(double X,double Y)
    {
        // An 18 m concave takeoff, tabletop and 24 m downhill landing.
        // Feather both shoulders into the free-drive area.
        const double D=X-LipX;
        if(D < -18. || D > LandingEnd)return 0.;
        const double T=D<0. ? FMath::Square(1.+D/18.) : 1.-FMath::SmoothStep(18.,double(LandingEnd),D);
        return Rise*T*(1.-FMath::SmoothStep(5.,12.,FMath::Abs(Y-JumpY)));
    }
    inline const FVector2D Bank(165,92);
    constexpr double Radius=38.;
    inline double BankHeight(double Distance)
    {
        // A smooth 3.6 m rise over 20 m with a gentler outside runoff.
        return 3.6*FMath::SmoothStep(28.,48.,Distance)*(1.-FMath::SmoothStep(48.,65.,Distance));
    }

    struct FPool
    {
        double X,Y,RX,RY;
        double Edge(double A) const
        {
            return 1.+.105*FMath::Sin(3.*A+Y)+.06*FMath::Sin(5.*A+X)+.04*FMath::Sin(9.*A);
        }
        float Depth(double U,double V) const
        {
            const double A=(U-X)/RX, B=(V-Y)/RY;
            if(FMath::Abs(A)>1.21 || FMath::Abs(B)>1.21)return 0;
            const double D=FMath::Sqrt(A*A+B*B)/Edge(FMath::Atan2(B,A));
            return float(1.-FMath::SmoothStep(.53,1.,D));
        }
    };
    inline constexpr FPool Pools[]={{-126,105,9,4.8},{-104,61,6,8},{125,-92,12,6},{109,-25,7,4}};
    inline float Wetness(const FVector& Point)
    {
        const FVector P=(Point-Origin)*.01;
        if(FMath::Abs(P.X)>240 || FMath::Abs(P.Y)>190)return 0;
        for(const auto& Pool:Pools) if(const float Wet=Pool.Depth(P.X,P.Y); Wet>0)return Wet;
        return 0;
    }
}
