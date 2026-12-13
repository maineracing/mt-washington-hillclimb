#include "CarTour.h"
#include "CarHillFilm.h"
#include "CarLab.h"
#include "Audio.h"
#include "AudioDevice.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/InputComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

namespace
{
struct FShot { ECarTourShot Id; float Start; const TCHAR* Title; };
constexpr FShot Shots[] = {
    {ECarTourShot::Bodywork, 0, TEXT("Hill Climb Car")},
    {ECarTourShot::Setup, 6, TEXT("Chassis setup")},
    {ECarTourShot::Circuit, 12, TEXT("Handling circuit")},
    {ECarTourShot::Acceleration, 17, TEXT("Power delivery")},
    {ECarTourShot::Cockpit, 23, TEXT("Inside the roll cage")},
    {ECarTourShot::Corner, 29, TEXT("Through the bend")},
    {ECarTourShot::Debrief, 35, TEXT("Run summary")}
};
constexpr float TourLength = 41;
const FShot& ShotAt(float Time)
{
    for (int32 I = UE_ARRAY_COUNT(Shots)-1; I > 0; --I)
        if (Time >= Shots[I].Start) return Shots[I];
    return Shots[0];
}
FString CaptureDirectory() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Tour")); }
}

ECarTourShot FCarTour::Shot() const { return ShotAt(Time).Id; }
const TCHAR* FCarTour::Title() const { return ShotAt(Time).Title; }
float FCarTour::Duration() { return TourLength; }
float FCarTour::DriveStart() { return Shots[int32(ECarTourShot::Circuit)].Start; }
float FCarTour::ShotFraction() const
{
    const auto& S = ShotAt(Time);
    const int32 Next = int32(S.Id)+1;
    const float End = Next < UE_ARRAY_COUNT(Shots) ? Shots[Next].Start : TourLength;
    return FMath::Clamp((Time-S.Start)/(End-S.Start),0.f,1.f);
}

void ACarPawn::SetPresentationInput(bool Enable)
{
    auto* PC=Cast<APlayerController>(GetController());
    if(!Enable){
        if(PC && TourInput)PC->PopInputComponent(TourInput);
        if(TourInput)TourInput->DestroyComponent();
        TourInput=nullptr;
        return;
    }
    TourInput = NewObject<UInputComponent>(this);
    TourInput->RegisterComponent();
    TourInput->Priority = 100;
    TourInput->bBlockInput = true;
    for (const FKey Key : {EKeys::Tab,EKeys::F7,EKeys::F10,EKeys::Escape,EKeys::Gamepad_FaceButton_Right})
        TourInput->BindKey(Key,IE_Pressed,this,&ACarPawn::LeavePresentation);
    if(Study.Active()){
        TourInput->BindKey(Study.IsReplay()?EKeys::F9:EKeys::F8,IE_Pressed,this,&ACarPawn::EndSetupStudy);
        if(Study.IsReplay()){
            TourInput->BindKey(EKeys::SpaceBar,IE_Pressed,this,&ACarPawn::ToggleReplayPause);
            TourInput->BindKey(EKeys::Left,IE_Pressed,this,&ACarPawn::StepReplayBack);
            TourInput->BindKey(EKeys::Right,IE_Pressed,this,&ACarPawn::StepReplayForward);
        }
    }
    PC->PushInputComponent(TourInput);
}

void ACarPawn::LeavePresentation()
{
    if(Study.Active())EndSetupStudy();
    else if(SpringComparison.Active)EndSpringComparison();
    else EndTour();
}

void ACarPawn::StartTour()
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || Study.Active() || SpringComparison.Active || Tour.Active || !bSetupOpen || bHistoryOpen || bBenchRunning) return;
    Tour = {};
    Tour.Active = true;
    Tour.Capture = FParse::Param(FCommandLine::Get(),TEXT("CarTourCapture"));
    bControllerMenuOpen = false;
    SetPresentationInput(true);
    if (Tour.Capture) {
        IFileManager::Get().MakeDirectory(*CaptureDirectory(),true);
        if (auto* Device = GetWorld()->GetAudioDeviceRaw()) Device->StartRecording(nullptr,TourLength+1);
    }
}

void ACarPawn::EndTour()
{
    if (!Tour.Active) return;
    SetPresentationInput(false);
    const bool Capturing = Tour.Capture;
    Tour.Active = false;
    if (Capturing) FinishTourCapture();
    OpenGarage();
}

void ACarPawn::FinishTourCapture()
{
    bool Saved = false;
    if (auto* Device = GetWorld()->GetAudioDeviceRaw()) {
        float Channels = 0, Rate = 0;
        const auto& Samples = Device->StopRecording(nullptr,Channels,Rate);
        if (!Samples.IsEmpty() && Channels >= 1 && Rate >= 8000) {
            TArray<int16> Pcm;
            Pcm.Reserve(Samples.Num());
            for (float Sample : Samples)
                Pcm.Add(FMath::RoundToInt(FMath::Clamp(Sample,-1.f,1.f)*32767));
            TArray<uint8> Wave;
            SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Pcm.GetData()),Pcm.Num()*sizeof(int16),int32(Channels),int32(Rate));
            Saved = FFileHelper::SaveArrayToFile(Wave,*(CaptureDirectory()/TEXT("mix.wav")));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Walkthrough recorded %d frames, peak %.1f km/h, distance %.1f m"),Tour.Frames,Tour.PeakKmh,Tour.DistanceM);
    FPlatformMisc::RequestExitWithStatus(false,Saved && Tour.Time>=TourLength ? 0 : 1);
}

void ACarPawn::UpdateTour(float Delta)
{
    const ECarTourShot Previous = Tour.Shot();
    Tour.Time += Delta;
    if (Tour.Time >= TourLength) { EndTour(); return; }
    if (Previous != Tour.Shot()) {
        if (auto* PC = Cast<APlayerController>(GetController()))
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        if (Tour.Shot() == ECarTourShot::Circuit) {
            SelectCircuitDriver(ECarCircuitDriver::Limit);
            if (!bOnCircuit) { EndTour(); return; }
            Tour.LastPosition = GetActorLocation();
        }
    }
    if (bOnCircuit) {
        const FVector Position = GetActorLocation();
        const float Kmh = GetVelocity().Size2D()*.036f;
        Tour.DistanceM += FVector::Dist2D(Position,Tour.LastPosition)*.01f;
        Tour.LastPosition = Position;
        Tour.PeakKmh = FMath::Max(Tour.PeakKmh,Kmh);
        if (Tour.TimeTo40 < 0 && Kmh >= 40 && Tour.PreviousKmh < 40)
            Tour.TimeTo40 = Tour.Time-FCarTour::DriveStart()-Delta*(Kmh-40)/(Kmh-Tour.PreviousKmh);
        Tour.PreviousKmh = Kmh;
    }
    if (Tour.Capture) {
        const FString Name = FString::Printf(TEXT("frame-%05d.png"),Tour.Frames++);
        FScreenshotRequest::RequestScreenshot(CaptureDirectory()/Name,false,false);
    }
}

void ACarPawn::CalcCamera(float Delta, FMinimalViewInfo& View)
{
    Super::CalcCamera(Delta,View);
    FrameLabCamera(Delta,View);
    // Check the final camera, including walkthroughs and replays. Hide just
    // the seated body when looking through the helmet, leaving the arms visible.
    const FVector Head=DriverBody->GetComponentTransform().TransformPosition(FVector(-20,-34,118));
    DriverBody->SetVisibility(FVector::DistSquared(Head,View.Location)>25.*25.,false);
}

void ACarPawn::FrameLabCamera(float Delta, FMinimalViewInfo& View)
{
    if (FCarHillFilm::Enabled()) { FCarHillFilm::Camera(View); return; }
    if(Study.IsReplay() && Study.Frames.IsValidIndex(Study.Frame)){
        const auto& Frame=Study.Frames[Study.Frame];
        const FVector Target(Frame.Hub.X,Frame.Hub.Y,26);
        View.Location=Target+FVector(90,-255,42);
        View.Rotation=(Target-View.Location).Rotation();
        View.FOV=48;
        return;
    }
    const auto Cockpit=[&](){
        View.Location=GetActorTransform().TransformPosition(DriverEye());
        View.Rotation=(GetActorQuat()*FRotator(CockpitPitch,0,0).Quaternion()).Rotator();
        View.FOV=CockpitFov;View.PerspectiveNearClipPlane=2;
    };
    if(SpringComparison.Active && !SpringComparison.Finished){
        const auto& Run=SpringComparison;
        const auto& Pass=Run.Passes[Run.Pass];
        if(Pass.TurnInM>=0 && Run.TrackM>Pass.TurnInM && Run.TrackM<Pass.TurnInM+59){Cockpit();return;}
        const FRotator Heading(0,GetActorRotation().Yaw,0);
        const bool Apex=Pass.TurnInM>=0 && Run.TrackM>=Pass.TurnInM+59;
        const FVector Eye=GetActorLocation()+Heading.RotateVector(Apex?FVector(570,-440,150):FVector(-555,-225,95));
        const FVector At=GetActorLocation()+Heading.RotateVector(FVector(0,0,64));
        View.Location=Eye;View.Rotation=(At-Eye).Rotation();View.FOV=Apex?48:53;
        return;
    }
    if (!Tour.Active) {
        if(!bSetupOpen && DriveView==ECarDriveView::Cockpit)Cockpit();
        if (HillCourse && !bSetupOpen) ApplyHillCamera(Delta,View);
        return;
    }
    const float T = Tour.ShotFraction();
    const auto Shot = Tour.Shot();
    const FRotator Yaw(0,GetActorRotation().Yaw,0);
    const FVector Car = GetActorLocation();
    auto Aim = [&](const FVector& Eye, const FVector& At, float Fov) {
        View.Location = Eye;
        View.Rotation = (At-Eye).Rotation();
        View.FOV = Fov;
        View.bConstrainAspectRatio = false;
    };
    auto LocalShot = [&](FVector Eye, FVector At, float Fov) {
        Aim(Car+Yaw.RotateVector(Eye),Car+Yaw.RotateVector(At),Fov);
    };
    switch (Shot) {
    case ECarTourShot::Bodywork: {
        const float Angle = FMath::DegreesToRadians(-25.f-39.f*T);
        LocalShot(FVector(890*FMath::Cos(Angle),890*FMath::Sin(Angle),139+36*T),FVector(12,0,76),44);
        break;
    }
    case ECarTourShot::Setup:
        LocalShot(FVector(265-325*T,-650,88+28*T),FVector(15-45*T,0,67),49);
        break;
    case ECarTourShot::Circuit: {
        const auto* Route = LabTrack->Route.Get();
        const FVector Start = Route->GetLocationAtDistanceAlongSpline(0,ESplineCoordinateSpace::World);
        const FRotator Heading = Route->GetDirectionAtDistanceAlongSpline(0,ESplineCoordinateSpace::World).Rotation();
        Aim(Start+Heading.RotateVector(FVector(-2400+900*T,2150-380*T,1050-150*T)),
            Start+Heading.RotateVector(FVector(3100+700*T,-650,500)),66);
        break;
    }
    case ECarTourShot::Acceleration:
        LocalShot(FVector(620-200*T,710,110+40*T),FVector(0,0,68),47);
        break;
    case ECarTourShot::Cockpit:
        Cockpit();
        break;
    case ECarTourShot::Corner:
        LocalShot(FVector(-670,-305-185*T,250+240*T),FVector(135,0,45),58);
        break;
    case ECarTourShot::Debrief:
        LocalShot(FVector(-610+100*T,420,123+25*T),FVector(-25,0,62),44);
        break;
    }
}

void ACarLabHUD::DrawTour(ACarPawn* C)
{
    const auto& Tour = C->Tour;
    const float S = FMath::Min(Canvas->SizeX/1440.f,Canvas->SizeY/770.f);
    if (S <= 0) return;
    const float W = Canvas->SizeX/S, H = Canvas->SizeY/S;
    const FLinearColor Ink(.94,.97,.96), Mint(.31,.90,.77), Muted(.62,.74,.77), Panel(.012,.025,.031,.94);
    auto Text = [&](const FString& Words, float X, float Y, float Size, FLinearColor Color) {
        DrawText(Words,Color,X*S,Y*S,GEngine->GetMediumFont(),Size*S,false);
    };
    auto Rect = [&](float X,float Y,float Width,float Height,FLinearColor Color) {
        DrawRect(Color,X*S,Y*S,Width*S,Height*S);
    };
    Rect(0,0,W,40,Panel);
    Text(TEXT("VEHICLE LAB    /    HILL CLIMB CAR"),30,9,.86f,Ink);
    if (!Tour.Capture) {
        Text(TEXT("END TOUR   /   TAB"),W-177,9,.78f,Muted);
        AddHitBox(FVector2D((W-202)*S,0),FVector2D(202*S,40*S),TEXT("EndTour"),true);
    }
    const float Y = H-106;
    Rect(0,Y,W,106,Panel);
    Rect(0,Y,W,2,FLinearColor(.13,.20,.22));
    Rect(0,Y,W*Tour.Time/FCarTour::Duration(),2,Mint);
    Text(FString::Printf(TEXT("%02d / %02d     FACILITY TOUR"),int32(Tour.Shot())+1,int32(UE_ARRAY_COUNT(Shots))),30,Y+19,.69f,Mint);
    Text(Tour.Title(),28,Y+41,1.82f,Ink);
    int32 Column = 0;
    auto Metric = [&](const TCHAR* Name,const FString& Value) {
        const float X = W*.47f+Column++*W*.174f;
        Rect(X-15,Y+25,1,55,FLinearColor(.16,.23,.24));
        Text(Name,X,Y+22,.72f,Muted);
        Text(Value,X,Y+48,1.20f,Ink);
    };
    if(Tour.Shot()==ECarTourShot::Cockpit || Tour.Shot()==ECarTourShot::Corner){
        // Both circuit bends turn right. FL is the outside front tire.
        Rect(24,24,278,111,Panel);
        Text(TEXT("OUTSIDE FRONT  /  LAST 5 s"),38,32,.78f,Ink);
        Text(TEXT("Load   0–8 kN"),38,55,.73f,Mint);
        Text(FString::Printf(TEXT("Spring   0–%.0f cm"),C->SuspensionMaxRaiseCm+C->SuspensionMaxDropCm),151,55,.73f,FLinearColor(1,.66,.26));
        DrawCornerHistory(C,0,38,79,250,42,S,8000);
    }
    switch (Tour.Shot()) {
    case ECarTourShot::Bodywork:
        Metric(TEXT("VEHICLE MASS"),FString::Printf(TEXT("%.0f kg"),C->VehicleMassKg));
        Metric(TEXT("PEAK TORQUE"),FString::Printf(TEXT("%.0f Nm"),C->EngineTorqueNm));
        Metric(TEXT("FRONT WEIGHT"),FString::Printf(TEXT("%.0f %%"),C->FrontWeightFraction*100));
        break;
    case ECarTourShot::Setup:
        Metric(TEXT("FRONT SPRING"),FString::Printf(TEXT("%.1f kN/m"),C->FrontSpringRate*.001f));
        Metric(TEXT("REAR SPRING"),FString::Printf(TEXT("%.1f kN/m"),C->RearSpringRate*.001f));
        Metric(TEXT("DAMPING   F / R"),FString::Printf(TEXT("%.2f / %.2f"),C->FrontDampingRatio,C->RearDampingRatio));
        break;
    case ECarTourShot::Circuit:
        Metric(TEXT("CIRCUIT LENGTH"),FString::Printf(TEXT("%.3f km"),C->LabTrack->Route->GetSplineLength()*.00001f));
        Metric(TEXT("DRIVER"),TEXT("Limit AI"));
        Metric(TEXT("LIVE SPEED"),FString::Printf(TEXT("%.0f km/h"),Tour.PreviousKmh));
        break;
    case ECarTourShot::Debrief:
        Metric(TEXT("PEAK THIS RUN"),FString::Printf(TEXT("%.0f km/h"),Tour.PeakKmh));
        Metric(TEXT("LAUNCH TO 40 KM/H"),Tour.TimeTo40 < 0 ? TEXT("Pending") : FString::Printf(TEXT("%.2f s"),Tour.TimeTo40));
        Metric(TEXT("DISTANCE DRIVEN"),FString::Printf(TEXT("%.0f m"),Tour.DistanceM));
        break;
    default:
        Metric(TEXT("LIVE SPEED"),FString::Printf(TEXT("%.0f km/h"),Tour.PreviousKmh));
        if (Tour.Shot() == ECarTourShot::Corner) {
            const auto Left=C->ReadCorner(0),Right=C->ReadCorner(1);
            const bool Ready=Left.Valid&&Right.Valid;
            Metric(TEXT("FRONT LOAD   L / R"),Ready?FString::Printf(TEXT("%.1f / %.1f kN"),Left.LoadN*.001f,Right.LoadN*.001f):TEXT("Pending"));
            Metric(TEXT("COMPRESSION   L / R"),Ready?FString::Printf(TEXT("%.1f / %.1f cm"),Left.CompressionCm,Right.CompressionCm):TEXT("Pending"));
        } else {
            Metric(TEXT("ENGINE SPEED"),FString::Printf(TEXT("%.0f rpm"),C->Movement()->GetEngineRotationSpeed()));
            Metric(TEXT("THROTTLE / BRAKE"),FString::Printf(TEXT("%.0f / %.0f %%"),C->Throttle*100,C->Brake*100));
        }
        break;
    }
}

void ACarLabGameMode::TickTourTest(ACarPawn* Car)
{
    if (WorkflowStage==0) {
        Car->OpenGarage();
        Car->SetupRow=5;
        Car->AdjustSetup(1);
        WorkflowReference=Car->SetupJson();
        Car->GarageAction(TEXT("Tour"));
        WorkflowStage=1;
    }
    if (WorkflowStage==1 && Car->Tour.Shot()==ECarTourShot::Acceleration) {
        Car->EndTour();
        if (!Car->bSetupOpen || Car->bOnCircuit || Car->IsAIDriving() || Car->Tour.Active) {
            bWroteReport=true;
            WriteLabTest(TestName,MakeShared<FJsonObject>(),false);
            return;
        }
        Car->StartTour();
        WorkflowStage=2;
    }
    if (WorkflowStage==2 && Car->Tour.Active)
        MaxSpeed=FMath::Max(MaxSpeed,float(Car->GetVelocity().Size2D()*.036f));
    if ((WorkflowStage==2 && !Car->Tour.Active) || Elapsed>65.f) {
        const auto& Tour=Car->Tour;
        auto Report=MakeShared<FJsonObject>();
        Report->SetNumberField(TEXT("peak_kmh"),Tour.PeakKmh);
        Report->SetNumberField(TEXT("drive_distance_m"),Tour.DistanceM);
        Report->SetNumberField(TEXT("launch_to_40_s"),Tour.TimeTo40);
        const bool SameSetup=FJsonValueObject(WorkflowReference)==FJsonValueObject(Car->SetupJson());
        Report->SetBoolField(TEXT("setup_retained"),SameSetup);
        const bool Passed=WorkflowStage==2 && !Tour.Active && Tour.Time>=Tour.Duration()
            && Car->bSetupOpen && !Car->IsAIDriving() && !Car->bBenchRunning && SameSetup
            && FMath::IsNearlyEqual(Tour.PeakKmh,MaxSpeed,1.f) && MaxSpeed>40
            && Tour.DistanceM>100 && Tour.TimeTo40>0 && Tour.TimeTo40<Tour.Time;
        bWroteReport=true;
        WriteLabTest(TestName,Report,Passed);
    }
}
