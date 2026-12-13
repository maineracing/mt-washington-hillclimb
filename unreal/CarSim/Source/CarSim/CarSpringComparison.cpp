#include "CarSpringComparison.h"
#include "CarLab.h"
#include "Algo/BinarySearch.h"
#include "Audio.h"
#include "AudioDevice.h"
#include "AudioMixerDevice.h"
#include "AudioMixerPlatformNonRealtime.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
FString PassDirectory(int32 Pass)
{
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("SpringComparison")/(Pass==0?TEXT("A"):TEXT("B")));
}
}

FSpringPoint FSpringPass::At(float M) const
{
    if(Points.IsEmpty())return {};
    const int32 I=Algo::LowerBoundBy(Points,M,&FSpringPoint::TrackM);
    if(!I)return Points[0];
    if(I==Points.Num())return Points.Last();
    const auto& A=Points[I-1];const auto& B=Points[I];
    const float T=(M-A.TrackM)/(B.TrackM-A.TrackM);
    return {M,FMath::Lerp(A.LoadN,B.LoadN,T),FMath::Lerp(A.CompressionCm,B.CompressionCm,T),FMath::Lerp(A.SpeedKmh,B.SpeedKmh,T)};
}

void ACarPawn::StartSpringComparison()
{
    if(!GetController() || !bSetupOpen || bHistoryOpen || bBenchRunning || Study.Active() || Tour.Active || SpringComparison.Active)return;
    auto& Run=SpringComparison;
    Run={};
    Run.Active=true;
    Run.PriorRate=FrontSpringRate;
    Run.Capture=FParse::Param(FCommandLine::Get(),TEXT("CarSpringFilm"));
    SetPresentationInput(true);
    BeginExperimentClock();
    BeginSpringPass();
}

void ACarPawn::BeginSpringPass()
{
    auto& Run=SpringComparison;
    Run.TrackM=Run.Elapsed=0;
    Run.Frames=Run.CaptureTick=0;
    FrontSpringRate=Run.Rates[Run.Pass];
    DriveTrack();
    if(!bOnCircuit){EndSpringComparison();return;}
    SelectCircuitDriver(ECarCircuitDriver::Limit);
    if(Run.Capture){
        IFileManager::Get().MakeDirectory(*PassDirectory(Run.Pass),true);
        Run.Csv=TEXT("frame,track_m,turn_in_m,front_rate_n_m,fl_load_n,fl_compression_cm,speed_kmh,brake\n");
    }
}

void ACarPawn::EndSpringComparison()
{
    auto& Run=SpringComparison;
    if(!Run.Active)return;
    SetPresentationInput(false);
    Run.Active=false;
    if(!Run.Finished){
        RestoreExperimentClock();
        FrontSpringRate=Run.PriorRate;
        OpenGarage();
        if(Run.Capture)FPlatformMisc::RequestExitWithStatus(false,2);
    }
}

void ACarPawn::CaptureSpringPoint(const FSpringPoint& Reading)
{
    auto& Run=SpringComparison;
    const FString Dir=PassDirectory(Run.Pass);
    if(Run.Pass==0 && Run.Frames==0){
        if(auto* Device=GetWorld()->GetAudioDeviceRaw())Device->StartRecording(nullptr,20);
    }
    Run.Csv+=FString::Printf(TEXT("%d,%.5f,%.5f,%.0f,%.4f,%.5f,%.4f,%.5f\n"),
        Run.Frames,Reading.TrackM,Run.Passes[Run.Pass].TurnInM,FrontSpringRate,Reading.LoadN,Reading.CompressionCm,Reading.SpeedKmh,Brake);
    FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("frame-%05d.png"),Run.Frames++),false,false);
}

void ACarPawn::UpdateSpringComparison(float Delta)
{
    auto& Run=SpringComparison;
    if(!bExperimentClockApplied)return;
    if(Run.Capture && Run.Pass==0){
        auto* Mixer=static_cast<Audio::FMixerDevice*>(GetWorld()->GetAudioDeviceRaw());
        auto* Backend=Mixer?Mixer->GetAudioMixerPlatform():nullptr;
        if(!Backend || !Backend->IsNonRealtime()){EndSpringComparison();return;}
        Mixer->Update(true);
        static_cast<Audio::FMixerPlatformNonRealtime*>(Backend)->RenderAudio(Delta);
    }
    Run.Elapsed+=Delta;
    if(Run.Elapsed>65 || !bOnCircuit || !IsAIDriving()){
        EndSpringComparison();
        GarageMessage=TEXT("The spring comparison ended before both cars reached the exit.");
        return;
    }
    Run.TrackM=TrackProgress*LabTrack->Route->GetSplineLength()*.01f;
    if(Run.TrackM>800 || Run.TrackM<Run.CaptureStartM)return;
    auto& Pass=Run.Passes[Run.Pass];
    const auto FL=ReadCorner(0);
    if(!FL.Valid)return;
    const FSpringPoint Point{Run.TrackM,FL.LoadN,FL.CompressionCm,float(GetVelocity().Size2D()*.036)};
    if(Pass.TurnInM<0 && Run.TrackM>180 && Steering>.035f)Pass.TurnInM=Run.TrackM;
    if(Pass.Points.IsEmpty() || Run.TrackM>=Pass.Points.Last().TrackM+.25f)Pass.Points.Add(Point);
    if(Run.TrackM<Run.FinishM){
        if(Run.Capture && Run.CaptureTick++%4==0)CaptureSpringPoint(Point);
        return;
    }
    if(Pass.TurnInM<0){EndSpringComparison();GarageMessage=TEXT("No steering onset was detected on this pass.");return;}
    if(Run.Capture){
        const FString Dir=PassDirectory(Run.Pass);
        if(!FFileHelper::SaveStringToFile(Run.Csv,*(Dir/TEXT("telemetry.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){
            EndSpringComparison();return;
        }
        if(Run.Pass==0){
            if(auto* Device=GetWorld()->GetAudioDeviceRaw()){
                float Channels=0,Rate=0;
                const auto& Samples=Device->StopRecording(nullptr,Channels,Rate);
                if(Samples.Num() && Channels>=1 && Rate>=8000){
                    TArray<int16> PCM;PCM.Reserve(Samples.Num());
                    for(float Value:Samples)PCM.Add(FMath::RoundToInt(FMath::Clamp(Value,-1.f,1.f)*32767));
                    TArray<uint8> Wave;
                    SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(PCM.GetData()),PCM.Num()*sizeof(int16),int32(Channels),int32(Rate));
                    FFileHelper::SaveArrayToFile(Wave,*(Dir/TEXT("mix.wav")));
                }
            }
        }
    }
    if(Run.Pass==0){Run.Pass=1;BeginSpringPass();return;}
    Run.Finished=true;
    RestoreExperimentClock();
    FrontSpringRate=Run.PriorRate;
    OpenGarage();
    if(Run.Capture)FPlatformMisc::RequestExitWithStatus(false,0);
}

void ACarLabHUD::DrawSpringComparison(ACarPawn* Car)
{
    const auto& Run=Car->SpringComparison;
    const float S=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    const float W=Canvas->SizeX/S,H=Canvas->SizeY/S;
    const FLinearColor Panel(.015,.029,.040,.97),Ink(.93,.96,.97),Muted(.61,.70,.73),Aqua(.25,.89,.72),Gold(1,.68,.28);
    auto Box=[&](float X,float Y,float Width,float Height,FLinearColor C){DrawRect(C,X*S,Y*S,Width*S,Height*S);};
    auto Text=[&](const FString& Str,float X,float Y,float Size,FLinearColor C){DrawText(Str,C,X*S,Y*S,GEngine->GetMediumFont(),Size*S);};
    Box(W-188,18,164,34,Panel);Text(TEXT("RETURN TO GARAGE"),W-174,26,.82f,Ink);
    AddHitBox(FVector2D(W-188,18)*S,FVector2D(164,34)*S,TEXT("EndComparison"),true);
    const float Top=H-181;
    Box(20,Top,W-40,160,Panel);
    Text(Run.Finished?TEXT("East bend   /   apex comparison"):FString::Printf(TEXT("East bend   /   pass %s"),Run.Pass==0?TEXT("A"):TEXT("B")),38,Top+10,1.3f,Ink);
    const auto& Active=Run.Passes[Run.Pass];
    const float Offset=Run.TrackM-Active.TurnInM;
    Text(Run.Finished?TEXT("Both runs at the same apex  •  Original garage setup restored"):
        Active.TurnInM<0?TEXT("Approaching turn-in"):FString::Printf(TEXT("%.0f m from steering onset  •  Outside front left"),Offset),38,Top+43,.84f,Muted);
    for(int32 I=0;I<2;++I){
        const auto& Pass=Run.Passes[I];
        const float X=38+I*(W-62)*.5f;
        const FLinearColor Color=I==0?Aqua:Gold;
        Text(FString::Printf(TEXT("%s   /   %.0f kN/m front"),I==0?TEXT("A"):TEXT("B"),Run.Rates[I]/1000),X,Top+76,1.03f,Color);
        if(I>Run.Pass){Text(TEXT("Awaiting pass"),X,Top+111,.95f,Muted);continue;}
        const float Match=Run.Finished?Run.ApexM:(I==Run.Pass || Active.TurnInM<0?Run.TrackM:Pass.TurnInM+Offset);
        auto V=Pass.At(Match);
        if(!Run.Finished && I==Run.Pass){
            const auto FL=Car->ReadCorner(0);
            if(!FL.Valid){Text(TEXT("Awaiting tire contact data"),X,Top+111,.95f,Muted);continue;}
            V={Run.TrackM,FL.LoadN,FL.CompressionCm,float(Car->GetVelocity().Size2D()*.036)};
        } else if(Pass.Points.IsEmpty() || Match<Pass.Points[0].TrackM || Match>Pass.Points.Last().TrackM){
            Text(TEXT("Outside recorded section"),X,Top+111,.95f,Muted);continue;
        }
        Text(FString::Printf(TEXT("%.0f N     %.1f cm     %.0f km/h"),V.LoadN,V.CompressionCm,V.SpeedKmh),X,Top+108,1.15f,Ink);
    }
    if(!Run.Finished){
        Box(20,20,275,117,Panel);
        Text(TEXT("OUTSIDE FRONT  /  PAST 5 s"),34,27,.80f,Ink);
        Text(TEXT("Load  0–8 kN"),34,50,.79f,Aqua);
        Text(FString::Printf(TEXT("Spring  0–%.0f cm"),Car->SuspensionMaxRaiseCm+Car->SuspensionMaxDropCm),148,50,.79f,Gold);
        DrawCornerHistory(Car,0,34,77,245,46,S,8000);
    }
}

void ACarLabGameMode::TickSpringComparisonTest(ACarPawn* Car)
{
    auto& Run=Car->SpringComparison;
    if(WorkflowStage==0){
        Car->OpenGarage();
        Car->FrontSpringRate=62000;Car->ApplySetup();
        WorkflowReference=Car->SetupJson();
        Car->GarageAction(TEXT("SpringCompare"));
        WorkflowStage=1;
        return;
    }
    if(WorkflowStage==1 && Run.Elapsed>.4f){
        Car->LeavePresentation();
        WorkflowStage=2;
        return;
    }
    if(WorkflowStage==2){
        if(Run.Active || !Car->bSetupOpen || Car->IsExperimentClockActive() || Car->FrontSpringRate!=62000){
            bWroteReport=true;WriteLabTest(TestName,MakeShared<FJsonObject>(),false);return;
        }
        Car->StartSpringComparison();WorkflowStage=3;
    }
    if(WorkflowStage!=3)return;
    bSawBrakeSegments |= Car->BrakeLightsOn() && Car->Exterior->GetMaterial(Car->Exterior->GetMaterialIndex(TEXT("Lamp_StopSegments")))==Car->Exterior->GetMaterial(Car->Exterior->GetMaterialIndex(TEXT("Lamp_RedLED")));
    bSawBrakeRelease |= bSawBrakeSegments && !Car->BrakeLightsOn() && !Car->bSetupOpen;
    const auto& History=Car->WheelHistory;
    if(History.Num()>90){
        const double Span=History.Last().Time-History[0].Time;
        bSawFiveSeconds |= Span>=4.9 && Span<=5.001 && History.Last().Corners[0].Valid;
    }
    if(Run.Finished || Elapsed>90 || !Run.Active){
        const auto& A=Run.Passes[0];const auto& B=Run.Passes[1];
        const auto First=A.At(Run.ApexM),Second=B.At(Run.ApexM);
        const bool Complete=Run.Finished && A.Points.Num()>350 && B.Points.Num()>350
            && A.TurnInM>180 && B.TurnInM>180 && A.TurnInM<Run.ApexM && B.TurnInM<Run.ApexM
            && First.LoadN>2000 && Second.LoadN>2000 && First.CompressionCm>Second.CompressionCm
            && bSawBrakeSegments && bSawBrakeRelease && bSawFiveSeconds
            && Car->bSetupOpen && !Car->IsExperimentClockActive()
            && FJsonValueObject(WorkflowReference)==FJsonValueObject(Car->SetupJson());
        auto Report=MakeShared<FJsonObject>();
        Report->SetBoolField(TEXT("service_brake_segments_lit"),bSawBrakeSegments);
        Report->SetBoolField(TEXT("service_brake_segments_released"),bSawBrakeRelease);
        Report->SetBoolField(TEXT("live_five_second_window"),bSawFiveSeconds);
        Report->SetNumberField(TEXT("turn_in_a_m"),A.TurnInM);
        Report->SetNumberField(TEXT("turn_in_b_m"),B.TurnInM);
        Report->SetNumberField(TEXT("apex_fl_a_n"),First.LoadN);
        Report->SetNumberField(TEXT("apex_fl_b_n"),Second.LoadN);
        Report->SetNumberField(TEXT("apex_fl_a_cm"),First.CompressionCm);
        Report->SetNumberField(TEXT("apex_fl_b_cm"),Second.CompressionCm);
        Car->EndSpringComparison();
        bWroteReport=true;WriteLabTest(TestName,Report,Complete && !Run.Active);
    }
}
