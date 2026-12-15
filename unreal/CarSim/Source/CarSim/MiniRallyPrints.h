#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// One cross section, every 32 cm along the forest loop. Four centimetres
// across the road gives seven samples across the current 28 cm tire.
// The history has a fixed cost even if the car runs hundreds of laps.
struct FMiniRallyPrints
{
    static constexpr int Center=135, Count=2*Center+1;
    static constexpr double Pitch=.04;
    std::uint8_t Ink[Count]={};
    // Relative depth of loose aggregate. Every column starts with one
    // unit. A tire can sweep a bank back across a previously cleared line.
    float Loose[Count];
    FMiniRallyPrints(){for(auto& Grain:Loose)Grain=1.f;}

    static double Lateral(int Column){return (Column-Center)*Pitch;}

    // Spill across several cells beyond the contact patch. If the edge
    // is full, leave the excess at its source, including on the verge.
    float Bank(int Start,int Direction,float Supply)
    {
        constexpr float Profile[]={.16f,.30f,.27f,.17f,.10f};
        float Moved=0;
        for(float Weight:Profile){
            if(Start<0 || Start>=Count)break;
            const float Share=std::min(4.f-Loose[Start],Supply*Weight);
            Loose[Start]+=Share;
            Moved+=Share;
            Start+=Direction;
        }
        return Moved;
    }

    void Stamp(double From,double To,double TireWidth,float Load,float Slide,bool Soil)
    {
        if(Load<=.02f || TireWidth<=0.)return;
        const double Left=std::min(From,To),Right=std::max(From,To);
        const double Radius=.5*TireWidth+.045*Slide;
        const int First=std::max(0,Center+int(std::floor((Left-Radius-.04)/Pitch)));
        const int Last=std::min(Count-1,Center+int(std::ceil((Right+Radius+.04)/Pitch)));
        const float Opacity=std::min(.83f,(.31f+.34f*Slide)*std::sqrt(Load)*(Soil?1.18f:1.f));
        const int LeftBank=Center+int(std::floor((Left-Radius-.045)/Pitch));
        const int RightBank=Center+int(std::ceil((Right+Radius+.045)/Pitch));
        const float Sweep=std::min(.74f,(.22f+.32f*Slide)*std::sqrt(Load))*(Soil?.52f:1.f);
        for(int J=First;J<=Last;++J){
            const double Y=Lateral(J);
            const double D=std::max(0.,std::max(Left-Y,Y-Right));
            const double Edge=std::clamp((Radius+.026-D)/.070,0.,1.);
            const double Texture=1.-.17*std::pow(std::sin(7.*D/Radius),2.);
            // Fill the remaining contrast gradually on successive passes.
            Ink[J]+=std::uint8_t(std::round((255-Ink[J])*Opacity*Edge*Texture));
            if(Edge>0.){
                const float Available=Loose[J]*Sweep*float(Edge);
                const float RightShare=float(std::clamp(.5+(Y-.5*(Left+Right))/(Right-Left+2.*Radius),0.,1.));
                Loose[J]-=Bank(LeftBank,-1,Available*(1.f-RightShare));
                Loose[J]-=Bank(RightBank,1,Available*RightShare);
            }
        }
    }
};
