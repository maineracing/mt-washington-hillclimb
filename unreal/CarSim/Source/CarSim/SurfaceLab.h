#pragma once
#include "CoreMinimal.h"
#include "CarTires.h"
#include "RallyTires.h"

// The summer and winter pads keep their own coordinates. Distances here are
// metres, with +X down the straight and +Y to the driver's right.
namespace SurfaceLab
{
inline const FVector Origin(-400000.,0.,2000.);
inline constexpr int Count=13;
inline double Center(int L){ return (L-6)*28.; }
inline int Lane(double Y){return FMath::Clamp(FMath::FloorToInt((Y+14.)/28.)+6,0,Count-1);}
inline FVector Local(const FVector& P){return (P-Origin)*.01;}
inline bool Inside(const FVector& P){
    return FMath::Abs(P.X-Origin.X)<26500 && FMath::Abs(P.Y-Origin.Y)<21000 && FMath::Abs(P.Z-Origin.Z)<300.;
}
inline const TCHAR* Title(int L){
    static const TCHAR* const Labels[]={
        TEXT("Pavement"),TEXT("Loose gravel"),TEXT("Soil"),TEXT("75% gravel   25% soil"),
        TEXT("50% gravel   50% soil"),TEXT("25% gravel   75% soil"),TEXT("50% pavement   50% gravel"),
        TEXT("Damp gravel   50% wetness"),TEXT("Wet gravel"),TEXT("Pavement left   /   wet gravel right"),
        TEXT("Wet gravel left   /   pavement right"),TEXT("Transitions every 40 m"),TEXT("Patchy gravel and soil")};
    static_assert(UE_ARRAY_COUNT(Labels)==Count);
    return L>=0 && L<Count ? Labels[L] : TEXT("Unknown lane");
}
struct FMix {
    float Paved,Soil,Wet;
    float Gravel()const{return 1.f-Paved-Soil;}
    const TCHAR* Label()const{
        if(Paved==1.f)return TEXT("paved");
        if(Paved>0)return TEXT("pave_gravel");
        if(Wet>.75f)return TEXT("wet_gravel");
        if(Wet>0)return TEXT("damp_gravel");
        if(Soil==1.f)return TEXT("soil");
        if(Soil==0)return TEXT("gravel");
        return Soil<.375f?TEXT("g75_s25"):Soil>.625f?TEXT("g25_s75"):TEXT("g50_s50");
    }
};
inline FMix At(double X,double Y){
    const int L=Lane(Y);
    const FMix P{1,0,0},G{0,0,0},S{0,1,0},W{0,0,1};
    if(FMath::Abs(Y-Center(L))>9. || FMath::Abs(X)>245.)return G;
    switch(L){
        case 0:return P;
        case 1:return G;
        case 2:return S;
        case 3:case 4:case 5:return {0,(L-2)*.25f,0};
        case 6:return {.5f,0,0};
        case 7:return {0,0,.5f};
        case 8:return W;
        case 9:case 10:return ((Y<Center(L))==(L==9))?P:W;
        case 11:{
            const FMix Bands[]={P,G,S,W};
            return Bands[(FMath::FloorToInt((X+200.)/40.)+40)%4];
        }
        default:{
            const double Field=FMath::Sin(.57*X+.42*Y)+.64*FMath::Cos(1.45*Y-.23*X)+.39*FMath::Sin(1.6*X-.55*Y);
            return {0,FMath::Clamp(.5f+.43f*float(Field),0.f,1.f),0};
        }
    }
}
struct FPatch {float Grip,Response;};
inline FPatch Patch(FMix Mix,ECarTire Type,float SpeedCm){
    // Same paved reference as CarDrivingSuite. The other two coefficients
    // are checked against the cooked physical assets when the site is built.
    static const FName Loose(TEXT("PM_LooseGravel")),Earth(TEXT("PM_OffRoad"));
    const auto P=CarTires::Contact(Type,NAME_None),G=CarTires::Contact(Type,Loose),S=CarTires::Contact(Type,Earth);
    float Grip=Mix.Paved*.70f*P.Grip+Mix.Gravel()*.34f*G.Grip+Mix.Soil*.23f*S.Grip;
    float Response=Mix.Paved*P.Response+Mix.Gravel()*G.Response+Mix.Soil*S.Response;
    RallyTires::WetContact(false,Mix.Wet,SpeedCm,Grip,Response);
    return {Grip,Response};
}
inline FMix FromWorld(FVector Hit){const auto P=Local(Hit);return At(P.X,P.Y);}
inline FPatch Tread(FVector Hit,FVector Offset,ECarTire Type,float SpeedCm){
    FPatch Out{};
    for(float Factor:{-1.f,0.f,1.f}){
        const auto Part=Patch(FromWorld(Hit+Offset*Factor),Type,SpeedCm);
        Out.Grip+=Part.Grip/3.f; Out.Response+=Part.Response/3.f;
    }
    return Out;
}
}
