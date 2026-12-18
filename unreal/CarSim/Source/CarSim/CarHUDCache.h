#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class USplineComponent;
class UFont;

bool TestCarHUDCache(class FJsonObject& Report);

// Per-HUD game-thread state. Only invariant layout data is retained.
struct FCarHUDCache
{
    static constexpr int32 MapSegments=128;
    bool UpdateMap(const USplineComponent& Route);
    FVector2D MapPoints[MapSegments+1];
    const FSlateFontInfo& Bold(int32 Pixels);
    const TArray<FString>& GarageLines(const FString& Message,float Width,const UFont* Font,
        TFunctionRef<float(const FString&)> Measure);
    const TArray<FString>& TraceLines(const FString& Message,int32 Columns,bool Skidpad=false);

private:
    TWeakObjectPtr<const USplineComponent> MapRoute;
    int32 MapVersion=0;
    TMap<int32,FSlateFontInfo> Fonts;
    TWeakObjectPtr<const UFont> GarageFont;
    FString GarageText;
    float GarageWidth=0;
    TArray<FString> GarageRows;
    struct FTraceLabel
    {
        FString Text;
        int32 Width;
        bool Skidpad;
        TArray<FString> Rows;
    };
    TArray<FTraceLabel> Labels;
};
