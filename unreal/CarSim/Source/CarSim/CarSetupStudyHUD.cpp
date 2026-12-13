#include "CarLab.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"

void ACarLabHUD::DrawSetupStudy(ACarPawn* Car)
{
    const auto& Run=Car->Study;
    using EPhase=FSetupStudy::EPhase;
    const float Scale=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    const float Width=Canvas->SizeX/Scale, Height=Canvas->SizeY/Scale;
    const FLinearColor Panel(.012,.025,.037,.95), Ink(.93,.96,.98), Muted(.62,.71,.75), Mint(.29,.91,.75), Gold(1,.68,.28);
    auto Box=[&](float X,float Y,float W,float H,FLinearColor C){DrawRect(C,X*Scale,Y*Scale,W*Scale,H*Scale);};
    auto Text=[&](const FString& Str,float X,float Y,float Size,FLinearColor C){DrawText(Str,C,X*Scale,Y*Scale,GEngine->GetMediumFont(),Size*Scale);};
    auto Button=[&](FName Name,const TCHAR* Label,float X,float W){
        Box(X,18,W,38,Panel);Text(Label,X+12,27,.85f,Ink);
        AddHitBox(FVector2D(X,18)*Scale,FVector2D(W,38)*Scale,Name,true);
    };
    if(!Run.Film)Button(TEXT("EndStudy"),TEXT("RETURN TO GARAGE"),Width-190,168);
    if(Run.Phase==EPhase::Failed){
        Box(20,Height-122,Width-40,100,Panel);
        Text(TEXT("Run incomplete"),38,Height-109,1.3f,Gold);
        Text(Run.Status,38,Height-65,.95f,Ink);
        return;
    }
    if(Run.IsReplay()){
        if(Run.Phase!=EPhase::Playback){
            Box(20,Height-127,Width-40,106,Panel);
            Text(TEXT("Recording the front-left wheel"),38,Height-114,1.35f,Ink);
            Text(Car->BenchStatus,38,Height-68,1.f,Mint);
            return;
        }
        const auto& Frame=Run.Frames[Run.Frame];
        const float Top=Height-145;
        Box(20,Top,Width-40,125,Panel);
        int32 Bump=0;
        while(Bump+1<Run.BumpXcm.Num() && Frame.Hub.X>(Run.BumpXcm[Bump]+Run.BumpXcm[Bump+1])*.5f)++Bump;
        Text(FString::Printf(TEXT("Front left   /   %.0f mm bump"),Run.HeightMm[Bump]),38,Top+8,1.3f,Ink);
        Text(FString::Printf(TEXT("%.2f kN load"),Frame.LoadN/1000),38,Top+53,1.1f,Mint);
        Text(FString::Printf(TEXT("%.1f cm compression"),Frame.CompressionCm),222,Top+53,1.1f,Gold);
        Text(FString::Printf(TEXT("%s    /    %.1f km/h    /    0.25x    /    %.2f s"),Frame.Contact?TEXT("CONTACT"):TEXT("AIR"),Frame.SpeedKmh,Frame.Time-Run.Frames[0].Time),38,Top+89,.87f,Muted);
        const float Left=Width*.50f, Right=Width-44, Y=Top+107, GraphH=66;
        Text(FString::Printf(TEXT("Load  0–%.1f kN"),Run.MaxLoadN/1000),Left,Top+7,.79f,Mint);
        Text(FString::Printf(TEXT("Compression  0–%.0f cm"),Run.TravelCm),Left+175,Top+7,.79f,Gold);
        const double Start=Run.Frames[0].Time, Span=Run.Frames.Last().Time-Start;
        auto GraphX=[&](const FWheelReplayFrame& P){return Left+float((P.Time-Start)/Span)*(Right-Left);};
        auto Line=[&](float X,float Y1,float X2,float Y2,FLinearColor C,float Thick){DrawLine(X*Scale,Y1*Scale,X2*Scale,Y2*Scale,C,Thick*Scale);};
        Line(Left,Y,Right,Y,Muted,1);
        for(int32 I=1;I<Run.Frames.Num();++I){
            const auto& A=Run.Frames[I-1];const auto& B=Run.Frames[I];
            const float X1=GraphX(A),X2=GraphX(B);
            Line(X1,Y-GraphH*A.LoadN/Run.MaxLoadN,X2,Y-GraphH*B.LoadN/Run.MaxLoadN,Mint,1.5f);
            Line(X1,Y-GraphH*A.CompressionCm/Run.TravelCm,X2,Y-GraphH*B.CompressionCm/Run.TravelCm,Gold,1.5f);
        }
        Line(GraphX(Frame),Y-GraphH-7,GraphX(Frame),Y+3,Ink,2);
        if(!Run.Film){
            Button(TEXT("ReplayPause"),Run.Paused?TEXT("PLAY / SPACE"):TEXT("PAUSE / SPACE"),22,139);
            Button(TEXT("ReplayRestart"),TEXT("RESTART"),170,94);
            if(Run.Paused)Text(TEXT("Left / right to step one sample"),23,63,.83f,Ink);
        }
        return;
    }
    const bool Finished=Run.Phase==EPhase::Results;
    const float Top=Height-(Finished?230:197);
    Box(20,Top,Width-40,Height-Top-21,Panel);
    Text(TEXT("Front springs   /   25 m right skidpad"),38,Top+9,1.3f,Ink);
    Text(Finished?TEXT("Measured lap averages   /   Original setup restored"):Car->BenchStatus,38,Top+46,.87f,Muted);
    for(int32 I=0;I<2;++I){
        const float X=38+I*(Width-65)*.5f;
        Text(FString::Printf(TEXT("%s   /   %.0f kN/m front"),I?TEXT("B"):TEXT("A"),FSpringComparison::Rates[I]/1000),X,Top+76,1.f,I?Gold:Mint);
        const auto& R=Run.Results[I];
        if(!R.Valid){
            Text(I==Run.Pass?TEXT("Driving at the 30 km/h target"):TEXT("Awaiting pass"),X,Top+113,.93f,Muted);
            continue;
        }
        Text(FString::Printf(TEXT("Outside FL  %.2f cm      Inside FR  %.0f N"),R.OutsideCompressionCm,R.InsideLoadN),X,Top+107,1.f,Ink);
        Text(FString::Printf(TEXT("Body roll  %+.2f deg      Speed  %.2f km/h"),R.RollDeg,R.SpeedKmh),X,Top+140,.91f,Muted);
    }
    if(Finished){
        const auto& A=Run.Results[0];
        const auto& B=Run.Results[1];
        const double Delta=B.OutsideCompressionCm-A.OutsideCompressionCm;
        const FString Effect=FMath::Abs(Delta)<.005 ? TEXT("the same outside-front compression")
            : FString::Printf(TEXT("%.2f cm %s outside-front compression"),FMath::Abs(Delta),Delta<0?TEXT("less"):TEXT("more"));
        Text(FString::Printf(TEXT("Firmer springs gave %s. Mean speeds differed by %.3f km/h."),
            *Effect,FMath::Abs(B.SpeedKmh-A.SpeedKmh)),38,Top+176,.92f,Mint);
    }
}
