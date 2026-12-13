#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void ACarLabHUD::DrawSkidpadTrace(ACarPawn* C,float Scale,float Width,float Height){
    const FLinearColor Ink(.88,.93,.96,1),Muted(.46,.58,.66,1),Mint(.12,.83,.64,1),Gold(1,.68,.2,1),Panel(.025,.043,.06,1),Grid(.12,.18,.22,1);
    auto Text=[&](const FString& S,float X,float Y,FLinearColor Color,float Size=.75f){DrawText(S,Color,X*Scale,(Y+MenuBarHeight)*Scale,GEngine->GetMediumFont(),Size*Scale,false);};
    auto Box=[&](float X,float Y,float W,float H,FLinearColor Color){DrawRect(Color,X*Scale,(Y+MenuBarHeight)*Scale,W*Scale,H*Scale);};
    auto Line=[&](float X,float Y,float X2,float Y2,FLinearColor Color,float Weight=1){DrawLine(X*Scale,(Y+MenuBarHeight)*Scale,X2*Scale,(Y2+MenuBarHeight)*Scale,Color,Weight*Scale);};
    auto Button=[&](FName Name,const FString& Label,float X,float Y,float W){Box(X,Y,W,32,Grid);Text(Label,X+10,Y+8,Ink,.7f);AddHitBox(FVector2D(X,Y+MenuBarHeight)*Scale,FVector2D(W,32)*Scale,Name,true);};
    auto Wrap=[&](const FString& Message,float Y,FLinearColor Color){TArray<FString> Words;Message.ParseIntoArray(Words,TEXT(" "),true);FString Row;for(const auto& Word:Words){if(Row.Len()+Word.Len()>38){Text(Row,38,Y,Color,.66f);Y+=18;Row.Empty();}if(!Row.IsEmpty())Row+=TEXT(" ");Row+=Word;}Text(Row,38,Y,Color,.66f);return Y+22;};
    Box(0,0,Width,Height,FLinearColor(.012,.022,.032,1));Box(22,22,Width-44,132,Panel);
    Text(TEXT("SKIDPAD RESPONSE"),42,39,Ink,1.55f);
    Text(TEXT("MEASURED LAP %  /  POSITION AROUND THE CIRCLE  /  UP-DOWN SELECT B"),42,80,Mint,.78f);
    Text(TEXT("LEFT-RIGHT cursor 1% / COMMA-PERIOD fine 0.1%    HOME B lateral peak    F pin A    M batch    F9 image"),42,114,Muted,.71f);
    Button(TEXT("Trace"),TEXT("RESULT TABLE / V"),Width-484,40,210);Button(TEXT("History"),TEXT("GARAGE / H"),Width-254,40,210);
    Box(22,172,282,Height-194,Panel);
    float Y=188;const float Pitch=FMath::Clamp((Height-190)/710.f,.85f,1.f);
    const auto A=C->BenchReference,B=C->SelectedBenchResult();
    auto Identity=[&](const TSharedPtr<FJsonObject>& Run,const TCHAR* Label,FLinearColor Color){
        Text(Label,38,Y,Color,.9f);Y+=26*Pitch;
        if(!Run.IsValid()){Text(TEXT("No saved reference"),38,Y,Muted);Y+=30*Pitch;return;}
        const auto P=Run->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"));
        const bool Skid=Run->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1");
        Text(Skid?(Run->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign"))>0?TEXT("SKIDPAD / RIGHT TURN"):TEXT("SKIDPAD / LEFT TURN")):TEXT("OTHER PROTOCOL / NO OVERLAY"),38,Y,Color,.65f);Y+=23*Pitch;
        Text(Run->GetStringField(TEXT("created_utc")).Left(19).Replace(TEXT("T"),TEXT(" "))+TEXT("Z"),38,Y,Muted,.62f);Y+=22*Pitch;
        Text(FString::Printf(TEXT("%.0f kg / %.0f%% front / CG Z %.0f cm"),P->GetNumberField(TEXT("mass_kg")),100*P->GetNumberField(TEXT("front_weight_fraction")),P->GetNumberField(TEXT("cg_height_cm"))),38,Y,Ink,.63f);Y+=22*Pitch;
        Text(FString::Printf(TEXT("Springs F/R %.0f / %.0f N/m"),P->GetNumberField(TEXT("front_spring_n_m")),P->GetNumberField(TEXT("rear_spring_n_m"))),38,Y,Ink,.65f);Y+=22*Pitch;
        Text(TEXT("Run ")+Run->GetStringField(TEXT("run_id")).Left(12),38,Y,Muted,.62f);Y+=33*Pitch;
    };
    Identity(A,TEXT("A / REFERENCE"),C->bTraceOverlay?Gold:Muted);Identity(B,TEXT("B / SELECTED"),Mint);
    Button(TEXT("TracePrev"),TEXT("PREVIOUS / UP"),38,Y,122);Button(TEXT("TraceNext"),TEXT("NEXT / DOWN"),170,Y,118);Y+=46*Pitch;
    if(C->SkidTraceB.Samples.IsEmpty()){
        Y=Wrap(C->TraceMessage,Y,Gold);Box(326,172,Width-348,Height-194,Panel);
        Text(TEXT("NO CHECKED SKIDPAD WAVEFORM"),354,202,Gold,1.1f);
        Text(TEXT("A completed, quality-gated run with its original CSV is required. V returns to the table."),354,250,Muted,.73f);return;
    }
    const auto& Trace=C->SkidTraceB;const int32 BI=Trace.Nearest(C->TraceCursorX),AI=C->bTraceOverlay?C->SkidTraceA.Nearest(C->TraceCursorX):INDEX_NONE;
    const auto& S=Trace.Samples[BI];
    Text(FString::Printf(TEXT("CURSOR / %.1f%% OF LAP"),C->TraceCursorX),38,Y,Mint,.85f);Y+=30*Pitch;
    Button(TEXT("TraceLeft"),TEXT("< / LEFT"),38,Y,119);Button(TEXT("TraceRight"),TEXT("RIGHT / >"),169,Y,119);Y+=44*Pitch;
    Text(FString::Printf(TEXT("B nearest %.2f%% / %.3f s"),S.LapPercent,S.V[1]),38,Y,Ink,.68f);Y+=23*Pitch;
    Text(FString::Printf(TEXT("B speed %.2f km/h"),S.V[8]),38,Y,Ink,.7f);Y+=28*Pitch;
    Y=Wrap(TEXT("120 Hz / saved checksum and numeric summaries verified."),Y,Muted);Y=Wrap(C->TraceReferenceMessage,Y,C->bTraceOverlay?Gold:Muted);
    const TCHAR* Titles[]={TEXT("INWARD LATERAL ACCELERATION / m/s2"),TEXT("SIGNED BODY ROLL FROM REST / deg"),TEXT("INWARD MEAN FRONT ROADWHEEL ANGLE / deg"),TEXT("DRIVER RADIAL ERROR / m")};
    const float X=326,W=Width-X-22,RowH=(Height-235)/4.f;
    auto GraphRect=[&](int32 Metric){
        const float Top=172+Metric*RowH;
        return FBox2D(FVector2D(X+60,Top+36),FVector2D(X+W-22,Top+RowH-10-26));
    };
    DrawCachedTrace(*C,FVector2D(X,172+MenuBarHeight)*Scale,FVector2D(W,4*RowH)*Scale,[&](){
        for(int32 Metric=0;Metric<4;++Metric){
            const float PY=172+Metric*RowH,H=RowH-10;
            const auto Graph=GraphRect(Metric);
            const float GX=Graph.Min.X,GY=Graph.Min.Y,GW=Graph.GetSize().X,GH=Graph.GetSize().Y;
            Box(X,PY,W,H,Panel);Text(Titles[Metric],X+16,PY+9,Ink,.75f);
            double Min=0,Max=0;auto Range=[&](const FCarSkidpadTrace& Data){for(const auto& Sample:Data.Samples){const double V=Sample.Value(Metric,Data.Direction);Min=FMath::Min(Min,V);Max=FMath::Max(Max,V);}};
            Range(Trace);if(C->bTraceOverlay)Range(C->SkidTraceA);const double Margin=FMath::Max((Max-Min)*.12,.02);Min-=Margin;Max+=Margin;
            auto PX=[&](double Percent){return GX+GW*float(FMath::Clamp(Percent,0.,100.)/100);};auto VY=[&](double Value){return GY+GH*float((Max-Value)/(Max-Min));};
            for(int32 I=0;I<=2;++I){const double V=Min+(Max-Min)*I/2;Line(GX,VY(V),GX+GW,VY(V),Grid);Text(FString::Printf(TEXT("%.2f"),V),X+6,VY(V)-6,Muted,.57f);}
            for(int32 I=0;I<=4;++I){const double P=25*I;Line(PX(P),GY,PX(P),GY+GH,Grid);Text(FString::Printf(TEXT("%.0f%%"),P),PX(P)-12,GY+GH+5,Muted,.57f);}
            auto Curve=[&](const FCarSkidpadTrace& Data,FLinearColor Color){for(int32 I=1;I<Data.Samples.Num();++I){const auto& Previous=Data.Samples[I-1];const auto& Sample=Data.Samples[I];Line(PX(Previous.LapPercent),VY(Previous.Value(Metric,Data.Direction)),PX(Sample.LapPercent),VY(Sample.Value(Metric,Data.Direction)),Color,1.25f);}};
            if(C->bTraceOverlay)Curve(C->SkidTraceA,Gold);Curve(Trace,Mint);
        }
    });
    for(int32 Metric=0;Metric<4;++Metric){
        const float PY=172+Metric*RowH;
        const auto Graph=GraphRect(Metric);
        const float CursorX=Graph.Min.X+Graph.GetSize().X*C->TraceCursorX/100.;
        Line(CursorX,Graph.Min.Y,CursorX,Graph.Max.Y,Ink,.8f);
        if(AI!=INDEX_NONE)Text(FString::Printf(TEXT("A %+.3f"),C->SkidTraceA.Samples[AI].Value(Metric,C->SkidTraceA.Direction)),X+W-245,PY+9,Gold,.7f);
        Text(FString::Printf(TEXT("B %+.3f"),S.Value(Metric,Trace.Direction)),X+W-120,PY+9,Mint,.7f);
    }
    Text(TEXT("Nearest real samples by measured angular lap %. Radial error describes the test driver; it is not a suspension measurement."),326,Height-51,Muted,.65f);
    Text(TEXT("Moderate-speed model comparison. Assumed rigid chassis, direct springs and raycast tires; real-car handling remains uncalibrated."),326,Height-31,Muted,.63f);
}
