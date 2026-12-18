#include "CarHUDCache.h"
#include "Components/SplineComponent.h"
#include "Engine/Font.h"
#include "Styling/CoreStyle.h"

bool FCarHUDCache::UpdateMap(const USplineComponent& Route)
{
    const int32 Version=Route.GetVersion();
    if(MapRoute.Get()==&Route && MapVersion==Version)return false;
    const float Length=Route.GetSplineLength();
    for(int32 I=0;I<=MapSegments;++I){
        const float Fraction=float(I)/MapSegments;
        const FVector P=Route.GetLocationAtDistanceAlongSpline(Length*Fraction,ESplineCoordinateSpace::Local);
        MapPoints[I]=FVector2D(P)*.005f;
    }
    MapRoute=&Route;
    MapVersion=Version;
    return true;
}

const FSlateFontInfo& FCarHUDCache::Bold(int32 Pixels)
{
    Pixels=FMath::Max(7,Pixels);
    if(const auto* Font=Fonts.Find(Pixels))return *Font;
    return Fonts.Add(Pixels,FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),Pixels));
}

const TArray<FString>& FCarHUDCache::GarageLines(const FString& Message,float Width,const UFont* Font,
    TFunctionRef<float(const FString&)> Measure)
{
    if(GarageWidth==Width && GarageFont.Get()==Font && GarageText.Equals(Message,ESearchCase::CaseSensitive))
        return GarageRows;
    GarageWidth=Width;
    GarageFont=Font;
    GarageText=Message;
    GarageRows.Reset();
    TArray<FString> Words;
    Message.ParseIntoArray(Words,TEXT(" "),true);
    FString Line;
    for(const auto& Word:Words){
        FString Next=Line.IsEmpty()?Word:Line+TEXT(" ")+Word;
        if(!Line.IsEmpty() && Measure(Next)>Width){
            if(GarageRows.Num()==2){Line+=TEXT("...");break;}
            GarageRows.Add(MoveTemp(Line));
            Next=Word;
        }
        Line=MoveTemp(Next);
    }
    GarageRows.Add(MoveTemp(Line));
    return GarageRows;
}

const TArray<FString>& FCarHUDCache::TraceLines(const FString& Message,int32 Columns,bool Skidpad)
{
    for(const auto& Label:Labels)
        if(Label.Width==Columns && Label.Skidpad==Skidpad && Label.Text.Equals(Message,ESearchCase::CaseSensitive))
            return Label.Rows;
    // A trace view uses at most three labels. Bound history across recordings.
    if(Labels.Num()>=8)Labels.Reset();
    auto& Label=Labels.Add_GetRef(FTraceLabel{Message,Columns,Skidpad,{}});
    TArray<FString> Words;
    Message.ParseIntoArray(Words,TEXT(" "),true);
    FString Row;
    for(const auto& Word:Words){
        if((Skidpad || !Row.IsEmpty()) && Row.Len()+Word.Len()+1>Columns){
            Label.Rows.Add(MoveTemp(Row));
            Row.Reset();
        }
        if(!Row.IsEmpty())Row+=TEXT(" ");
        Row+=Word;
    }
    if(Skidpad || !Row.IsEmpty())Label.Rows.Add(MoveTemp(Row));
    return Label.Rows;
}
