#pragma once
#include "SurfaceLab.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Immutable centreline and continuous material weights. Construction happens
// on the game thread. Each Chaos simulation retains its own map across restarts.
namespace CornerRoad {
inline bool Enabled(){return !FParse::Param(FCommandLine::Get(),TEXT("BaseRally"));}
inline bool Known(const FString& Key){return Key==TEXT("nefr-2021-shag-pond/forward") || Key==TEXT("nefr-2021-morton-cutoff/forward");}
using FMix=SurfaceLab::FMix;
struct FNode{
    FVector2D P;
    double Width,Soft;
    float Pave=0,Soil=0,Wet=0,Outer=0;
};
struct FPoint {
    FMix Mix{};
    double S=0,Side=0;
    bool Valid=false;
};
struct FMap{
    FVector Origin;
    double Length=0,Step=0;
    TArray<FNode> Nodes;
    TMap<FIntPoint,TArray<int32>> Cells;
    TArray<int32> Peaks;
    static FIntPoint Key(FVector2D P){return FIntPoint(FMath::FloorToInt(P.X/12.),FMath::FloorToInt(P.Y/12.));}
    void Finish(double Distance,bool Loop,int Salt){
        Length=Distance;Step=Length/(Nodes.Num()-1);
        const int N=Nodes.Num();
        const int Span=FMath::Max(2,FMath::RoundToInt((Loop?10.:16.)/Step));
        const double Gap=Loop?48.:78.;
        TArray<double> Curves;Curves.SetNumZeroed(N);
        for(int I=0;I<N;++I){
            const auto C=Key(Nodes[I].P);
            for(int A=-1;A<=1;++A)for(int B=-1;B<=1;++B)Cells.FindOrAdd(C+FIntPoint(A,B)).Add(I);
            if(I<Span || I+Span>=N)continue;
            const auto V=(Nodes[I].P-Nodes[I-Span].P).GetSafeNormal();
            const auto W=(Nodes[I+Span].P-Nodes[I].P).GetSafeNormal();
            Curves[I]=FMath::Atan2(V.X*W.Y-V.Y*W.X,FVector2D::DotProduct(V,W));
        }
        TArray<int32> Rank;
        for(int I=1;I<N-1;++I){
            const double A=FMath::Abs(Curves[I]);
            if(I*Step>Gap*.55 && Length-I*Step>Gap*.55 && A>.095 &&
                A>=FMath::Abs(Curves[I-1]) && A>FMath::Abs(Curves[I+1]))Rank.Add(I);
        }
        Rank.Sort([&](int A,int B){return FMath::Abs(Curves[A])>FMath::Abs(Curves[B]);});
        for(int I:Rank)if(!Peaks.ContainsByPredicate([&](int J){return Step*FMath::Abs(I-J)<Gap;}))Peaks.Add(I);
        Peaks.Sort();
        for(int I=0;I<N;++I){
            auto& R=Nodes[I];
            R.Soil=float(R.Soft);
            for(int K=0;K<Peaks.Num();++K){
                const int A=Peaks[K];
                const double X=(I-A)*Step/Gap;
                if(X<-.5 || X>.5)continue;
                // A lead-in and runout on each side of the apex. Most of
                // the grade is shared across the road, with a softer outside.
                const float In=FMath::SmoothStep(-.49,-.14,X);
                const float Out=1.-FMath::SmoothStep(.17,.50,X);
                const float Weight=In*Out;
                const float Cross=FMath::SmoothStep(-.16,.19,X);
                const FMix Start[]={{0,.25f,0},{0,.5f,0},{0,.20f,.16f},{.22f,0,0},{0,.25f,0},{0,.16f,0}};
                const FMix End[]={{0,.5f,0},{0,.22f,0},{0,.12f,.38f},{0,.12f,0},{0,.72f,0},{.19f,0,0}};
                const int J=(K+Salt)%6;
                const float Clay=FMath::Lerp(Start[J].Soil,End[J].Soil,Cross);
                R.Soil=FMath::Lerp(float(R.Soft),FMath::Lerp(Clay,.75f+.25f*Clay,float(R.Soft)),Weight);
                R.Pave=(1.f-R.Soft)*Weight*FMath::Lerp(Start[J].Paved,End[J].Paved,Cross);
                R.Wet=Weight*FMath::Lerp(Start[J].Wet,End[J].Wet,Cross);
                R.Outer=(Curves[A]>0?-1.f:1.f)*Weight;
                break;
            }
        }
        if(FParse::Param(FCommandLine::Get(),TEXT("CornerTrace"))){
            FString Report=TEXT("station_m,turn_deg,entry_soil,apex_soil,exit_soil,apex_paved,exit_wet\n");
            int H=FMath::RoundToInt(.16*Gap/Step);
            for(int A:Peaks)Report+=FString::Printf(TEXT("%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f\n"),A*Step,FMath::RadiansToDegrees(Curves[A]),Nodes[A-H].Soil,Nodes[A].Soil,Nodes[A+H].Soil,Nodes[A].Pave,Nodes[A+H].Wet);
            FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/TEXT("bends.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
    }
    FMix Row(int I,double Side)const{
        const auto& R=Nodes[I];
        const float Across=FMath::SmoothStep(.10,.96,Side*R.Outer/R.Width);
        const float Edge=FMath::SmoothStep(.76,1.,FMath::Abs(Side)/R.Width);
        const float Soil=FMath::Clamp(R.Soil+.16f*Across+.18f*Edge*FMath::Abs(R.Outer),0.f,1.f-R.Pave);
        return {R.Pave,Soil,R.Wet};
    }
    FPoint Find(FVector World)const{
        const FVector2D P=FVector2D(World-Origin)*.01;
        const auto* Candidates=Cells.Find(Key(P));
        if(!Candidates)return {};
        double Best=100.;int I=-1;
        for(int J:*Candidates){
            const double D=(P-Nodes[J].P).SizeSquared();
            if(D<Best){Best=D;I=J;}
        }
        if(I<0)return {};
        double Residual=1.e9,T=0,Side=0;int J=I;
        for(int K=FMath::Max(0,I-1);K<=FMath::Min(I,Nodes.Num()-2);++K){
            const auto V=Nodes[K+1].P-Nodes[K].P;
            const auto D=P-Nodes[K].P;
            const double U=FMath::Clamp(FVector2D::DotProduct(D,V)/FMath::Max(.00001,V.SizeSquared()),0.,1.);
            const double R=(D-V*U).SizeSquared();
            if(R<Residual){Residual=R;T=U;J=K;Side=(V.X*D.Y-V.Y*D.X)/FMath::Max(.001,V.Size());}
        }
        if(FMath::Sqrt(Residual)>FMath::Lerp(Nodes[J].Width,Nodes[J+1].Width,T))return {};
        const auto A=Row(J,Side),B=Row(J+1,Side);
        return {{FMath::Lerp(A.Paved,B.Paved,float(T)),FMath::Lerp(A.Soil,B.Soil,float(T)),FMath::Lerp(A.Wet,B.Wet,float(T))},(J+T)*Step,Side,true};
    }
};
using FPtr=TSharedPtr<const FMap,ESPMode::ThreadSafe>;
inline FPtr& Site(bool Mini){static FPtr Loop,Stage;return Mini?Loop:Stage;}
inline const TCHAR* Tag(FMix M){
    if(M.Wet>.08f)return TEXT("damp_gravel");
    if(M.Paved>.06f)return TEXT("pave_gravel");
    if(M.Soil<.06f)return TEXT("gravel");
    if(M.Soil>.94f)return TEXT("soil");
    return M.Soil<.375f?TEXT("g75_s25"):M.Soil>.625f?TEXT("g25_s75"):TEXT("g50_s50");
}
inline FString Description(FMix M){
    FString Text=FString::Printf(TEXT("%d%% gravel"),FMath::RoundToInt(100*M.Gravel()));
    if(M.Paved>.005f)Text+=FString::Printf(TEXT("   %d%% hard"),FMath::RoundToInt(M.Paved*100));
    if(M.Soil>.005f)Text+=FString::Printf(TEXT("   %d%% soil"),FMath::RoundToInt(M.Soil*100));
    if(M.Wet>.035f)Text+=TEXT("   DAMP");
    return Text;
}
inline FString Readout(bool Mini,FVector World){
    const auto& Ptr=Site(Mini); if(!Ptr)return {};
    const auto P=Ptr->Find(World);
    return P.Valid?Description(P.Mix):TEXT("Off line");
}
}
