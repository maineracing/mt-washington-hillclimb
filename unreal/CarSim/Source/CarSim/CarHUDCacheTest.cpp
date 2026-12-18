#include "CarHUDCache.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Styling/CoreStyle.h"

bool TestCarHUDCache(FJsonObject& Report)
{
    FCarHUDCache Cache;
    const auto Local=ESplineCoordinateSpace::Local;
    auto* Route=NewObject<USplineComponent>();
    Route->SetSplinePoints({FVector(0,0,0),FVector(1100,2100,50),FVector(2300,-800,0)},Local);
    Route->SetClosedLoop(true);
    int32 Builds=0;
    for(int Frame=0;Frame<120;++Frame){
        if(Cache.UpdateMap(*Route))++Builds;
    }
    Report.SetNumberField(TEXT("map_builds_120_frames"),Builds);
    if(Builds!=1)return false;
    for(int I=0;I<=FCarHUDCache::MapSegments;++I){
        const float U=float(I)/FCarHUDCache::MapSegments;
        const FVector P=Route->GetLocationAtDistanceAlongSpline(Route->GetSplineLength()*U,Local);
        if(Cache.MapPoints[I]!=FVector2D(P)*.005f)return false;
    }
    Route->SetLocationAtSplinePoint(0,FVector(100,200,0),Local);
    if(!Cache.UpdateMap(*Route) || !Cache.MapPoints[0].Equals(FVector2D(.5,1.),1.e-5))return false;
    if(!Cache.UpdateMap(*NewObject<USplineComponent>()))return false;
    Report.SetBoolField(TEXT("map_edit_and_replacement"),true);

    int32 Calls=0;
    auto Measure=[&](const FString& Text){++Calls;return float(Text.Len());};
    auto* Font=GEngine->GetMediumFont();
    const FString Message=TEXT("One two three four five");
    const auto& Lines=Cache.GarageLines(Message,5,Font,Measure);
    if(Lines.Num()!=3 || Lines[2]!=TEXT("three...") || !Calls)return false;
    const int32 First=Calls;
    for(int I=1;I<120;++I)Cache.GarageLines(Message,5,Font,Measure);
    Report.SetNumberField(TEXT("repeat_measurements"),Calls-First);
    if(Calls!=First || Cache.GarageLines(Message,30,Font,Measure).Num()!=1)return false;
    if(!Cache.GarageLines(Message.ToUpper(),30,Font,Measure)[0].Equals(Message.ToUpper(),ESearchCase::CaseSensitive))return false;
    if(Cache.TraceLines(Message,7).Num()!=4 || Cache.TraceLines(Message,30).Num()!=1 ||
       !Cache.TraceLines(TEXT(""),39).IsEmpty() || Cache.TraceLines(TEXT(""),39,true).Num()!=1)return false;
    for(int Size:{5,7,14,20,14}){
        const auto Expected=FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),FMath::Max(7,Size));
        if(!(Cache.Bold(Size)==Expected))return false;
    }
    Report.SetBoolField(TEXT("font_and_wrap"),true);
    return true;
}
