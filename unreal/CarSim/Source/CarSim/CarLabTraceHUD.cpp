#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/Engine.h"

// The four plot panels depend only on the selected recordings, signal and viewport.
void ACarLabHUD::DrawCachedTrace(const ACarPawn& Car, FVector2D Origin, FVector2D Extent, TFunctionRef<void()> DrawPlots)
{
    const FIntPoint Size(Canvas->SizeX,Canvas->SizeY);
    const bool Resize=!TraceTexture || TraceTexture->SizeX!=Size.X || TraceTexture->SizeY!=Size.Y;
    if(Resize || TraceOwner.Get()!=&Car || CachedTraceRevision!=Car.TraceRevision
        || CachedCorner!=Car.TraceCorner || bCachedRaw!=Car.bTraceRaw){
        if(Resize)
            TraceTexture=UKismetRenderingLibrary::CreateRenderTarget2D(this,Size.X,Size.Y,RTF_RGBA8_SRGB);
        if(!TraceTexture){DrawPlots();return;}
        UKismetRenderingLibrary::ClearRenderTarget2D(this,TraceTexture,FLinearColor(.012,.022,.032,1));
        UCanvas* TargetCanvas=nullptr;
        FVector2D TargetSize;
        FDrawToRenderTargetContext Context;
        UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this,TraceTexture,TargetCanvas,TargetSize,Context);
        if(!TargetCanvas){DrawPlots();return;}
        {
            TGuardValue<TObjectPtr<UCanvas>> CanvasGuard(Canvas,TargetCanvas);
            DrawPlots();
        }
        UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this,Context);
        CachedTraceRevision=Car.TraceRevision;
        CachedCorner=Car.TraceCorner;
        bCachedRaw=Car.bTraceRaw;
        TraceOwner=&Car;
    }
    const FVector2D Dimensions(Size.X,Size.Y);
    Canvas->K2_DrawTexture(TraceTexture,Origin,Extent,Origin/Dimensions,Extent/Dimensions,
        FLinearColor::White,BLEND_Opaque,0,FVector2D::ZeroVector);
}

void ACarLabHUD::DrawBenchTrace(ACarPawn* C,float Scale,float Width,float Height){
    const FLinearColor Ink(.88,.93,.96,1),Muted(.46,.58,.66,1),Mint(.12,.83,.64,1),Gold(1,.68,.2,1),Panel(.025,.043,.06,.98),Grid(.12,.18,.22,1);
    auto Text=[&](const FString& S,float X,float Y,FLinearColor Color,float Size=.8f){DrawText(S,Color,X*Scale,(Y+MenuBarHeight)*Scale,GEngine->GetMediumFont(),Size*Scale,false);};
    auto Box=[&](float X,float Y,float W,float H,FLinearColor Color){DrawRect(Color,X*Scale,(Y+MenuBarHeight)*Scale,W*Scale,H*Scale);};
    auto Line=[&](float X1,float Y1,float X2,float Y2,FLinearColor Color,float Thickness=1){DrawLine(X1*Scale,(Y1+MenuBarHeight)*Scale,X2*Scale,(Y2+MenuBarHeight)*Scale,Color,Thickness*Scale);};
    auto Button=[&](FName Name,const FString& Label,float X,float Y,float W){Box(X,Y,W,32,FLinearColor(.07,.13,.17,1));Text(Label,X+10,Y+8,Ink,.72f);AddHitBox(FVector2D(X,Y+MenuBarHeight)*Scale,FVector2D(W,32)*Scale,Name,true);};
    const float Compact=FMath::Clamp((Height-194)/706.f,.78f,1.f);
    auto Wrapped=[&](const FString& Message,float X,float Y,FLinearColor Color,int32 Chars=39){
        TArray<FString> Words;Message.ParseIntoArray(Words,TEXT(" "),true);FString Row;
        for(const auto& Word:Words){if(!Row.IsEmpty()&&Row.Len()+Word.Len()+1>Chars){Text(Row,X,Y,Color,.68f*Compact);Y+=18*Compact;Row.Empty();}if(!Row.IsEmpty())Row+=TEXT(" ");Row+=Word;}
        if(!Row.IsEmpty()){Text(Row,X,Y,Color,.68f*Compact);Y+=18*Compact;}return Y;
    };
    Box(0,0,Width,Height,FLinearColor(.012,.022,.032,1));
    const auto A=C->BenchReference,B=C->SelectedBenchResult();
    Box(22,22,Width-44,132,Panel);
    Text(TEXT("SUSPENSION RESPONSE"),42,39,Ink,1.55f);
    Text(TEXT("BUMP EXPERIMENTS  /  CHASSIS X IN METERS  /  UP-DOWN SELECT B"),42,80,Mint,.78f);
    Text(TEXT("LEFT-RIGHT cursor / COMMA-PERIOD fine    HOME B peak    N wheel    J raw / filtered    F pin A    M batch    F9 image"),42,114,Muted,.71f);
    Button(TEXT("Trace"),TEXT("RESULT TABLE / V"),Width-484,40,210);
    Button(TEXT("History"),TEXT("GARAGE / H"),Width-254,40,210);
    Box(22,172,282,Height-194,Panel);
    float SideY=188;
    auto Identity=[&](const TSharedPtr<FJsonObject>& Run,const TCHAR* Label,FLinearColor Color){
        Text(FString(Label)+(Run.IsValid()?(Run->GetStringField(TEXT("protocol"))==TEXT("smooth_bump_lane_v1")?TEXT(" / SMOOTH"):TEXT(" / SHARP")):TEXT("")),38,SideY,Color,.88f);SideY+=24*Compact;
        if(!Run.IsValid()){Text(TEXT("No saved reference"),38,SideY,Muted,.72f);SideY+=28*Compact;return;}
        const auto P=Run->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"));
        Text(Run->GetStringField(TEXT("created_utc")).Left(19).Replace(TEXT("T"),TEXT(" "))+TEXT("Z / ")+Run->GetStringField(TEXT("run_id")).Left(8),38,SideY,Muted,.59f);SideY+=20*Compact;
        Text(FString::Printf(TEXT("%.0f kg / %.0f%% front"),P->GetNumberField(TEXT("mass_kg")),P->GetNumberField(TEXT("front_weight_fraction"))*100),38,SideY,Ink,.72f);SideY+=20*Compact;
        Text(FString::Printf(TEXT("Springs F/R %.0f / %.0f N/m"),P->GetNumberField(TEXT("front_spring_n_m")),P->GetNumberField(TEXT("rear_spring_n_m"))),38,SideY,Ink,.65f);SideY+=20*Compact;
        Text(FString::Printf(TEXT("Damping F/R %.2f / %.2f"),P->GetNumberField(TEXT("front_damping_ratio")),P->GetNumberField(TEXT("rear_damping_ratio"))),38,SideY,Muted,.67f);SideY+=20*Compact;
        const auto Conditions=Run->GetObjectField(TEXT("conditions"));double Step=0;bool Study=false;
        if(Conditions->TryGetNumberField(TEXT("physics_step_s"),Step)&&Step>0){
            Conditions->TryGetBoolField(TEXT("numerical_step_study"),Study);
            Text(FString::Printf(TEXT("Step %.0f Hz%s"),1/Step,Study?TEXT(" / numerical study"):TEXT("")),38,SideY,Muted,.65f);
        }else Text(TEXT("Legacy timing / see result conditions"),38,SideY,Muted,.59f);
        if(Study){
            SideY+=20*Compact;const TSharedPtr<FJsonObject>* Timing=nullptr;bool Fixed=false;double Delta=0;FString Startup=TEXT("Startup timing not recorded");
            if(Run->TryGetObjectField(TEXT("execution_timing"),Timing)&&(*Timing)->TryGetBoolField(TEXT("prior_fixed_game_tick"),Fixed)){
                if(!Fixed)Startup=TEXT("Startup variable / inspection only");
                else if((*Timing)->TryGetNumberField(TEXT("prior_fixed_delta_s"),Delta)&&Delta>0)Startup=FString::Printf(TEXT("Startup fixed %.0f Hz"),1/Delta);
            }
            Text(Startup,38,SideY,Muted,.61f);
        }
        SideY+=30*Compact;
    };
    Identity(A,TEXT("A / REFERENCE"),C->bTraceOverlay?Gold:Muted);
    Identity(B,TEXT("B / SELECTED"),Mint);
    Button(TEXT("TracePrev"),TEXT("PREVIOUS / UP"),38,SideY,122);Button(TEXT("TraceNext"),TEXT("NEXT / DOWN"),170,SideY,118);SideY+=44*Compact;
    const TCHAR* Corners[]={TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")};
    Button(TEXT("TraceCorner"),FString::Printf(TEXT("WHEEL %s / N"),Corners[C->TraceCorner]),38,SideY,250);SideY+=42*Compact;
    Button(TEXT("TraceRaw"),C->bTraceRaw?TEXT("ACCEL: RAW / J"):TEXT("ACCEL: FILTERED / J"),38,SideY,250);SideY+=44*Compact;
    if(!B.IsValid()||C->TraceB.Samples.IsEmpty()){
        Wrapped(C->TraceMessage,38,SideY,Gold);
        Box(326,172,Width-348,Height-194,Panel);
        Text(TEXT("NO CHECKED WAVEFORM"),354,202,Gold,1.1f);
        Wrapped(C->TraceMessage,354,248,Ink,88);
        Text(TEXT("Select a bump result with recorded samples. V returns to the result table."),354,326,Muted,.78f);
        return;
    }
    const auto& Trace=C->TraceB;
    const int32 BI=Trace.Nearest(C->TraceCursorX),AI=C->bTraceOverlay?C->TraceA.Nearest(C->TraceCursorX):INDEX_NONE;
    const auto& BS=Trace.Samples[BI];
    Text(FString::Printf(TEXT("CURSOR X  %.3f m"),C->TraceCursorX),38,SideY,Mint,.85f);SideY+=25*Compact;
    Button(TEXT("TraceLeft"),TEXT("< / LEFT"),38,SideY,119);Button(TEXT("TraceRight"),TEXT("RIGHT / >"),169,SideY,119);SideY+=43*Compact;
    Text(FString::Printf(TEXT("Nearest B sample: %.3f m"),BS.X()),38,SideY,Ink,.68f);SideY+=21*Compact;
    if(AI!=INDEX_NONE){Text(FString::Printf(TEXT("Nearest A sample: %.3f m"),C->TraceA.Samples[AI].X()),38,SideY,Gold,.68f);SideY+=21*Compact;}
    Text(FString::Printf(TEXT("B speed %.2f km/h"),BS.V[4]),38,SideY,Ink,.7f);SideY+=25*Compact;
    SideY=Wrapped(B->GetBoolField(TEXT("completed"))?TEXT("B completed / samples checked"):TEXT("B incomplete / inspect partial response"),38,SideY,B->GetBoolField(TEXT("completed"))?Mint:Gold);
    SideY=Wrapped(Trace.bChecksumVerified?TEXT("Saved file checksum verified."):TEXT("Legacy file: numeric summary checked."),38,SideY,Muted);
    SideY+=8*Compact;Wrapped(C->TraceReferenceMessage,38,SideY,C->bTraceOverlay?Gold:Muted);
    const float RowH=(Height-235)/4.f;
    const float X=326,W=Width-X-22;
    auto GraphRect=[&](int32 Metric){
        const float Top=172+Metric*RowH;
        return FBox2D(FVector2D(X+58,Top+36),FVector2D(X+W-20,Top+RowH-10-(Metric==3?41:26)));
    };
    DrawCachedTrace(*C,FVector2D(X,172+MenuBarHeight)*Scale,FVector2D(W,4*RowH)*Scale,[&](){
        for(int32 Metric=0;Metric<4;++Metric){
            const float Y=172+Metric*RowH,H=RowH-10;
            Box(X,Y,W,H,Panel);
            FString Title=Metric==0?(C->bTraceRaw?TEXT("VERTICAL KINEMATIC ACCELERATION / RAW / m/s2"):FString::Printf(TEXT("VERTICAL KINEMATIC ACCELERATION / %.0f Hz LOW-PASS / m/s2"),Trace.FilterHz)):Metric==1?TEXT("COM HEAVE FROM STATIC REST / cm"):Metric==2?TEXT("PITCH EXCURSION FROM STATIC REST / deg"):FString::Printf(TEXT("%s SUSPENSION OFFSET / cm"),Corners[C->TraceCorner]);
            Text(Title,X+16,Y+9,Ink,.75f);
            const auto Graph=GraphRect(Metric);
            const float GX=Graph.Min.X,GY=Graph.Min.Y,GW=Graph.GetSize().X,GH=Graph.GetSize().Y;
            double Min=0,Max=0;
            auto Range=[&](const FCarBumpTrace& Data){for(const auto& S:Data.Samples){const double V=S.Value(Metric,C->TraceCorner,C->bTraceRaw);Min=FMath::Min(Min,V);Max=FMath::Max(Max,V);}};
            Range(Trace);if(C->bTraceOverlay)Range(C->TraceA);
            const double Pad=FMath::Max((Max-Min)*.12,.1);Min-=Pad;Max+=Pad;
            auto PX=[&](double V){return GX+GW*float((V-Trace.StartX)/(Trace.EndX-Trace.StartX));};
            auto PY=[&](double V){return GY+GH*float((Max-V)/(Max-Min));};
            for(int32 I=0;I<=2;++I){const double V=Min+(Max-Min)*I/2;Line(GX,PY(V),GX+GW,PY(V),Grid);Text(FString::Printf(TEXT("%.1f"),V),X+8,PY(V)-6,Muted,.6f);}
            Line(GX,PY(0),GX+GW,PY(0),Muted,.6f);
            for(int32 I=0;I<=4;++I){const double V=Trace.StartX+(Trace.EndX-Trace.StartX)*I/4;Line(PX(V),GY,PX(V),GY+GH,Grid);Text(FString::Printf(TEXT("%.1f"),V),PX(V)-13,GY+GH+5,Muted,.57f);}
            for(int32 I=0;I<Trace.EntryX.Num();++I){
                const float EX=PX(Trace.EntryX[I]);
                if(EX<GX||EX>GX+GW)continue;
                for(float DY=0;DY<GH;DY+=8)Line(EX,GY+DY,EX,GY+FMath::Min(DY+4,GH),FLinearColor(.28,.31,.24,1),.6f);
                if(Metric==0)Text(Trace.EntryLabels[I],EX+4,GY+2,Muted,.57f);
            }
            auto Curve=[&](const FCarBumpTrace& Data,FLinearColor Color){for(int32 I=1;I<Data.Samples.Num();++I){const auto& P=Data.Samples[I-1];const auto& S=Data.Samples[I];Line(PX(P.X()),PY(P.Value(Metric,C->TraceCorner,C->bTraceRaw)),PX(S.X()),PY(S.Value(Metric,C->TraceCorner,C->bTraceRaw)),Color,1.25f);}};
            if(C->bTraceOverlay)Curve(C->TraceA,Gold);Curve(Trace,Mint);
            if(Metric==3){
                auto Contact=[&](const FCarBumpTrace& Data,float CY,FLinearColor Color){Box(GX,CY,GW,4,Grid);for(int32 I=1;I<Data.Samples.Num();++I)if(Data.Samples[I].Contact(C->TraceCorner)){const float CX=PX(Data.Samples[I-1].X()),CW=PX(Data.Samples[I].X())-CX;Box(CX,CY,FMath::Max(CW,.4f),4,Color);}};
                if(C->bTraceOverlay)Contact(C->TraceA,Y+H-15,Gold);Contact(Trace,Y+H-8,Mint);
            }
        }
    });
    for(int32 Metric=0;Metric<4;++Metric){
        const float Y=172+Metric*RowH;
        const auto Graph=GraphRect(Metric);
        const float CursorX=Graph.Min.X+Graph.GetSize().X*(C->TraceCursorX-Trace.StartX)/(Trace.EndX-Trace.StartX);
        Line(CursorX,Graph.Min.Y,CursorX,Graph.Max.Y,Ink,.8f);
        if(AI!=INDEX_NONE)Text(FString::Printf(TEXT("A %+.2f"),C->TraceA.Samples[AI].Value(Metric,C->TraceCorner,C->bTraceRaw)),X+W-245,Y+9,Gold,.72f);
        Text(FString::Printf(TEXT("B %+.2f"),BS.Value(Metric,C->TraceCorner,C->bTraceRaw)),X+W-120,Y+9,Mint,.72f);
    }
    Text(TEXT("Dashed markers: nominal front-axle entry. Contact strips: solid = ray hit, gaps = no hit."),326,Height-51,Muted,.66f);
    Text(TEXT("Nearest-sample cursor. Road and timestep affect response. Rigid chassis / raycast tires; real-car ride accuracy is unvalidated."),326,Height-31,Muted,.63f);
}
