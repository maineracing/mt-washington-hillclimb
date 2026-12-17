#include "CarLab.h"
#include "CarMovement.h"
#include "CarPhysicsLog.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "SnapshotData.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"

// Input is generated from one driver recording, never from the reference outputs.
struct FSlideReplay
{
    TArray<double> Initial;
    TArray<FVector> Commands;
    int32 Frame=-120;
    TSharedRef<FJsonObject> Result=MakeShared<FJsonObject>();

    TSet<int32> Wanted;
    FString ShotDir;
    FDelegateHandle Handle;
    TArray<TSharedPtr<FJsonValue>> Shots;
    bool bConfirmed=false;

    ~FSlideReplay() { CheckShot(); }

    bool Plan(ACarPawn* Car)
    {
        FString Path;
        if(!FParse::Value(FCommandLine::Get(),TEXT("SlideShots="),Path))return true;
        TArray<FString> Lines;
        if(!FFileHelper::LoadFileToStringArray(Lines,*Path)||Lines.IsEmpty()||Lines.Num()>32)return false;
        ShotDir=FPaths::GetPath(Path);
        for(const auto& Line:Lines){
            int32 I=-1;
            if(!LexTryParseString(I,*Line)||!Commands.IsValidIndex(I)||Wanted.Contains(I))return false;
            Wanted.Add(I);
        }
        if(auto* PC=Car->GetWorld()->GetFirstPlayerController())
            if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
        Car->DriveView=ECarDriveView::Overhead;
        Car->ApplyCameraView();
        Car->CameraBoom->bEnableCameraLag=false;
        Car->CameraBoom->bEnableCameraRotationLag=false;
        Car->CameraBoom->TargetArmLength=1040;
        Car->CameraBoom->SetRelativeRotation(FRotator(-41,-12,0));
        Car->Camera->PostProcessSettings.MotionBlurAmount=0.f;
        return true;
    }

    bool CheckShot()
    {
        if(!Handle.IsValid())return true;
        FScreenshotRequest::OnScreenshotRequestProcessed().Remove(Handle);
        Handle.Reset();
        return bConfirmed;
    }

    bool Request(ACarPawn* Car)
    {
        if(!Wanted.Contains(Frame))return true;
        if(FScreenshotRequest::IsScreenshotRequested())return false;
        const uint64 Issued=GFrameCounter;
        const int32 Tick=Frame;
        bConfirmed=false;
        Handle=FScreenshotRequest::OnScreenshotRequestProcessed().AddWeakLambda(Car,[this,Car,Issued,Tick](){
            if(Issued!=GFrameCounter||bConfirmed)return;
            const auto& R=CastChecked<UCarMovement>(Car->Movement())->PowerReading;
            if(!R||!R->PhysicsLog||!R->PhysicsLog->HasLast)return;
            const FVector P=Car->GetActorLocation()*.01;
            auto Record=MakeShared<FJsonObject>();
            Record->SetNumberField(TEXT("tick"),Tick);
            Record->SetNumberField(TEXT("world_s"),Car->GetWorld()->GetTimeSeconds());
            Record->SetNumberField(TEXT("step"),double(R->PhysicsLog->Last.Step));
            Record->SetNumberField(TEXT("engine_frame"),double(Issued));
            Record->SetNumberField(TEXT("x_m"),P.X);
            Record->SetNumberField(TEXT("y_m"),P.Y);
            Record->SetNumberField(TEXT("z_m"),P.Z);
            Shots.Add(MakeShared<FJsonValueObject>(Record));
            bConfirmed=true;
        });
        FScreenshotRequest::RequestScreenshot(ShotDir/FString::Printf(TEXT("tick-%04d.png"),Tick),false,false);
        return true;
    }

    bool Read()
    {
        FString Path;
        TArray<FString> Lines;
        if(!FParse::Value(FCommandLine::Get(),TEXT("SlideFile="),Path) ||
           !FFileHelper::LoadFileToStringArray(Lines,*Path) || Lines.Num()<3 || Lines.Num()>3602 ||
           Lines[0]!=TEXT("slide-v1-120hz"))return false;
        for(int32 I=1; I<Lines.Num(); ++I)
        {
            TArray<FString> Fields;
            Lines[I].ParseIntoArray(Fields,TEXT(","),false);
            if(Fields.Num()!=(I==1?22:3))return false;
            TArray<double> Values;
            for(const auto& Field:Fields)
            {
                double V=0.;
                if(!LexTryParseString(V,*Field)||!FMath::IsFinite(V))return false;
                Values.Add(V);
            }
            if(I==1)Initial=MoveTemp(Values);
            else Commands.Emplace(Values[0],Values[1],Values[2]);
        }
        return true;
    }
};

void ACarLabGameMode::TickSlideReplay(ACarPawn* Car,float Delta)
{
    if(!SlideReplay)SlideReplay=MakeShared<FSlideReplay>();
    auto& S=*SlideReplay;
    auto Finish=[&](bool Ok,const TCHAR* Message){
        S.Result->SetArrayField(TEXT("captures"),S.Shots);
        S.Result->SetNumberField(TEXT("capture_version"),1);
        S.Result->SetStringField(TEXT("status"),Message);
        S.Result->SetNumberField(TEXT("frames"),S.Frame);
        S.Result->SetStringField(TEXT("driver"),Car->TelemetryPath);
        bWroteReport=true;
        WriteLabTest(TestName,S.Result,Ok);
    };
    if(!Car->bLogEveryFrame || !FMath::IsNearlyEqual(Delta,1.f/120.f,1.e-5f)){
        Finish(false,TEXT("Needs fixed 120 Hz and Pro logging"));return;
    }
    if(S.Frame==-120){
        if(!S.Read()){Finish(false,TEXT("Invalid fixture"));return;}
        Car->SetRoadWear(true);
        Car->DriveRally();
        if(!S.Plan(Car)){Finish(false,TEXT("Invalid shot plan"));return;}
        // Retain the observed gear without feeding measured engine or wheel speed back.
        const bool First=FParse::Param(FCommandLine::Get(),TEXT("SlideFirstGear"));
        Car->Movement()->SetUseAutomaticGears(!First);
        S.Result->SetBoolField(TEXT("fixed_first"),First);
        const bool Linear=FParse::Param(FCommandLine::Get(),TEXT("SlideLinear"));
        if(Linear)Car->Movement()->SteeringInputRate.InputCurveFunction=EInputFunctionType::LinearFunction;
        S.Result->SetStringField(TEXT("curve"),Linear?TEXT("linear"):TEXT("default"));
        if(!Car->OnRally()||!Car->UsesRaceCar()||!Car->MiniRallyRoad){
            Finish(false,TEXT("Missing Mini Rally or race preset"));return;
        }
    }
    if(S.Frame<0){++S.Frame;return;}
    auto* M=Car->Movement();
    if(S.Frame==0){
        const auto& V=S.Initial;
        auto Pose=M->GetSnapshot();
        if(Pose.WheelSnapshots.Num()!=4){Finish(false,TEXT("Missing wheels"));return;}
        Pose.Transform=FTransform(FRotator(V[4],V[5],V[3]),100.*FVector(V[0],V[1],V[2]));
        Pose.LinearVelocity=100.*FVector(V[6],V[7],V[8]);
        Pose.AngularVelocity=FVector(V[9],V[10],V[11])*(UE_DOUBLE_PI/180.);
        for(int32 I=0;I<4;++I){
            auto& W=Pose.WheelSnapshots[I];
            if(W.WheelRadius<=0){Finish(false,TEXT("Invalid wheel radius"));return;}
            W.WheelAngularVelocity=100.*V[14+I]/W.WheelRadius;
            W.SuspensionOffset=V[18+I];
            W.SteeringAngle=I<2?V[13]:0;
        }
        M->SetSnapshot(Pose);
        M->SetTargetGear(int32(V[12]),true);
        S.Result->SetNumberField(TEXT("start_s"),GetWorld()->GetTimeSeconds());
    }
    // No subsequent correction of location, heading, speed or steering response.
    if(!S.CheckShot()){Finish(false,TEXT("Capture not processed on requested frame"));return;}
    if(S.Frame>=S.Commands.Num()){Finish(!Car->bLogWriteFailed&&S.Shots.Num()==S.Wanted.Num(),TEXT("Input sequence ended"));return;}
    if(!S.Request(Car)){Finish(false,TEXT("Screenshot already pending"));return;}
    const auto& U=S.Commands[S.Frame++];
    Car->SetControls(U.X,U.Y,U.Z);
}
