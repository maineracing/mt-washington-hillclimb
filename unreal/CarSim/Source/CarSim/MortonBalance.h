#pragma once
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
namespace MortonBalance {
struct FSetup {
    float FrontBump=1, RearBump=1, FrontRebound=1, RearRebound=1, RearShare=-1;
    float Scale(bool Front,bool Bump) const {
        return Front ? (Bump ? FrontBump : FrontRebound) : (Bump ? RearBump : RearRebound);
    }
};
inline FSetup Settings(){
    FSetup S;
    if(!FParse::Param(FCommandLine::Get(),TEXT("RallyBalance")))return S;
    auto Value=[](const TCHAR* K,float& A,float Lo,float Hi){
        float V;
        if(FParse::Value(FCommandLine::Get(),K,V) && FMath::IsFinite(V))A=FMath::Clamp(V,Lo,Hi);
    };
    Value(TEXT("RideFB="),S.FrontBump,.5f,1.5f);
    Value(TEXT("RideRB="),S.RearBump,.5f,1.5f);
    Value(TEXT("RideFE="),S.FrontRebound,.5f,1.5f);
    Value(TEXT("RideRE="),S.RearRebound,.5f,1.5f);
    Value(TEXT("RideShare="),S.RearShare,.35f,.72f);
    return S;
}
}
