#pragma once
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
namespace MortonRide {
inline bool Active(bool Mini,const FString& Key,bool Loose){
    return Loose && (Mini || Key==TEXT("nefr-2021-morton-cutoff/forward") || Key==TEXT("nefr-2021-shag-pond/forward"));
}
struct FSpec {float Front=1,Rear=1,FD=1,RD=1,Bar=1;};
inline FSpec Read(bool Test){
    FSpec S;
    if(Test || FParse::Param(FCommandLine::Get(),TEXT("GravelRide"))){
        auto Param=[](const TCHAR* Key,float& V,float Min,float Max){
            float X=1;
            if(FParse::Value(FCommandLine::Get(),Key,X) && FMath::IsFinite(X))V=FMath::Clamp(X,Min,Max);
        };
        Param(TEXT("RideFront="),S.Front,.75f,1.3f);
        Param(TEXT("RideRear="),S.Rear,.75f,1.3f);
        Param(TEXT("RideFD="),S.FD,.65f,1.5f);
        Param(TEXT("RideRD="),S.RD,.65f,1.5f);
        Param(TEXT("RideBar="),S.Bar,0.f,12.f);
    }
    return S;
}
}
