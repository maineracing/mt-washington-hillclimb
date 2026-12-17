#include "WinWheel.h"
#include "../CarSettingsFile.h"
#include "WinWheelDevices.h"
#include "../CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
    bool ValidDeviceId(const FString& Id)
    {
        if (Id.Len()!=32) return false;
        for (const TCHAR Ch : Id) if (!FChar::IsHexDigit(Ch)) return false;
        return true;
    }

    FString Preference(const FString& Directory)
    {
        FString Value;
        FFileHelper::LoadFileToString(Value,*(Directory/TEXT("active.txt")));
        return Value;
    }
}

FWinWheel::FWinWheel(bool IsTest) : Devices(MakeUnique<FWinWheelDevices>())
{
    Directory=FPaths::ProjectSavedDir()/(IsTest ? TEXT("Tests/Wheel") : TEXT("Wheel"));
    if (IsTest) {
        Panel=FParse::Param(FCommandLine::Get(),TEXT("WheelPanel"));
        return;
    }
    FString Wheel, Pedals;
    if (Preference(Directory).Split(TEXT(":"),&Wheel,&Pedals) && ValidDeviceId(Wheel) &&
        (Pedals.IsEmpty() || ValidDeviceId(Pedals))) Select(Wheel,Pedals);
}

FWinWheel::~FWinWheel() = default;

FString FWinWheel::ProfilePath() const
{
    return Directory/(WheelId+TEXT("_")+PedalId+TEXT(".json"));
}

void FWinWheel::Select(const FString& Wheel, const FString& Pedals)
{
    Devices->Release();
    Feedback={};
    PeakForce=0;
    ForceFailed=false;
    LastForceTime=0;
    WheelId=Wheel;
    PedalId=Pedals;
    WheelName=TEXT("No wheel detected");
    PedalName=Pedals.IsEmpty() ? TEXT("Connected to wheel") : TEXT("Pedals disconnected");
    for (const auto& Item : Devices->List) {
        if (Item.Id==WheelId) WheelName=Item.Name;
        if (Item.Id==PedalId) PedalName=Item.Name;
    }
    Saved={};
    Enabled=!WheelId.IsEmpty() && Saved.Load(ProfilePath(),!PedalId.IsEmpty()) &&
        Preference(Directory)==WheelId+TEXT(":")+PedalId;
    Draft=Saved;
    Connected=Armed=false;
    Listening=-1;
    Step=EStep::Idle;
    Message.Reset();
}

void FWinWheel::Scan()
{
    if (!Devices->Enumerate()) Message=TEXT("Windows could not enumerate controllers. Check the driver and rescan.");
    NextScan=FPlatformTime::Seconds()+2.;
    if (WheelId.IsEmpty() && Devices->List.Num()) {
        Select(Devices->List[0].Id,FString());
        return;
    }
    for (const auto& Item : Devices->List) {
        if (Item.Id==WheelId) WheelName=Item.Name;
        if (Item.Id==PedalId) PedalName=Item.Name;
    }
}

void FWinWheel::Close()
{
    Panel=false;
    Navigation.Reset();
    Focus=NAME_None;
    if (PanelOwner.IsValid() && PanelInput.IsValid()) PanelOwner->PopInputComponent(PanelInput.Get());
    PanelOwner.Reset();
    PanelInput.Reset();
    // Restore the last explicitly enabled device pair if browsing was cancelled.
    FString Wheel, Pedals;
    if (Preference(Directory).Split(TEXT(":"),&Wheel,&Pedals) && ValidDeviceId(Wheel) &&
        (Pedals.IsEmpty() || ValidDeviceId(Pedals))) Select(Wheel,Pedals);
    else Select(FString(),FString());
}

bool FWinWheel::Commit(bool Enable)
{
    if (Enable && (!Connected || !Draft.Valid(!PedalId.IsEmpty()) ||
        Step!=EStep::Idle || Listening!=-1)) return false;
    IFileManager::Get().MakeDirectory(*Directory,true);
    const FString Path=Directory/TEXT("active.txt");
    const FString Next=Enable ? WheelId+TEXT(":")+PedalId : FString(TEXT("off"));
    FString Current;
    const bool Unchanged=FFileHelper::LoadFileToString(Current,*Path) && Current==Next;
    if ((Enable && !Draft.Save(ProfilePath())) || (!Unchanged && !CarSettings::Save(Path,Next))) {
        Message=TEXT("Cannot save calibration. Check write access to the Saved folder.");
        return false;
    }
    Enabled=Enable;
    if (Enable) Saved=Draft;
    Armed=false;
    return true;
}

void ACarPawn::ToggleWheelPanel()
{
    if (!WinWheel || bControllerMenuOpen || RenamePanel) return;
    if ((!bSetupOpen || bHistoryOpen) && QuickPage==EQuickPage::Closed) OpenControls();
    if ((!bSetupOpen || bHistoryOpen) && QuickPage==EQuickPage::Closed) return;
    if (WinWheel->Panel) WinWheel->Close();
    else {
        auto* PC=Cast<APlayerController>(GetController());
        if (!PC) return;
        if (QuickPage==EQuickPage::Closed) {
            // Keep garage bindings (including Enter to drive) behind the modal panel.
            if (!WheelMenuInput) {
                WheelMenuInput=NewObject<UInputComponent>(this);
                WheelMenuInput->RegisterComponent();
                WheelMenuInput->Priority=110;
                WheelMenuInput->bBlockInput=true;
                for (const FKey& Key : {EKeys::Escape,EKeys::F2,EKeys::Enter,EKeys::Up,EKeys::Down,
                    EKeys::Left,EKeys::Right,EKeys::Gamepad_DPad_Up,EKeys::Gamepad_DPad_Down,
                    EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Right,EKeys::Gamepad_FaceButton_Bottom,
                    EKeys::Gamepad_FaceButton_Right,EKeys::Gamepad_Special_Right})
                    WheelMenuInput->BindKey(Key,IE_Pressed,this,&ACarPawn::QuickKey);
            }
            PC->PushInputComponent(WheelMenuInput);
            WinWheel->PanelOwner=PC;
            WinWheel->PanelInput=WheelMenuInput.Get();
        }
        WinWheel->Focus=TEXT("Back");
        WinWheel->Navigation.Reset();
        WinWheel->Panel=true;
        if (!bTestMode) WinWheel->Scan();
    }
}

void FWinWheel::Tick(ACarPawn& Car, bool Human)
{
    ForceChannels.Reset();
    if (Panel && Car.QuickPage==ACarPawn::EQuickPage::Closed &&
        (!Car.bSetupOpen || Car.bHistoryOpen || Car.bControllerMenuOpen)) Close();
    if (!Panel && !Enabled && !Driving) return;
    const double Now=FPlatformTime::Seconds();
    if (!Connected && Now>=NextScan) Scan();
    if (Enabled && Saved.ForcePercent>0 && !Panel) {
        const auto* Player=Cast<APlayerController>(Car.GetController());
        if (Player && Player->WasInputKeyJustPressed(EKeys::End)) {
            Devices->Release();
            PeakForce=0;
            Saved.ForcePercent=Draft.ForcePercent=0;
            Car.RecordControlChange();
            if (!Saved.Save(ProfilePath()))
                Message=TEXT("Feedback stopped. Save at 0% to keep it off after restart.");
        }
    }
    const bool Request=Human && Enabled && !Panel && !ForceFailed && !Car.GetWorld()->IsPaused() &&
        Saved.ForcePercent>0 && Saved.Steering.Axis==0;
    FWheelSample Reading;
    const bool Available=!WheelId.IsEmpty() && Devices->Read(WheelId,PedalId,Reading,Request);
    Process(Car,Human,Available,Reading);
    if (!Available || !Request || !Devices->ForceReady()) {
        if (!Available) Devices->Release();
        if (Available && Request) ForceFailed=true;
        Feedback={};
        LastForceTime=0;
        return;
    }
    const float Dt=LastForceTime>0 ? float(Now-LastForceTime) : 0.f;
    LastForceTime=Now;
    const auto Input=FWheelForceInput::Read(Car);
    const float Turn=Saved.Turn(Sample);
    const int32 Percent=Driving && Armed ? Saved.ForcePercent : 0;
    const float Torque=Feedback.Update(Input,Turn,Dt,Percent,Saved.Feel);
    const float RequestTorque=Saved.MotorForce(Torque);
    const auto Result=Devices->SetForce(RequestTorque);
    const bool Ok=Result==EWheelForceResult::Sent;
    if(Car.bLogEveryFrame) {
        ForceChannels=TEXT(",g920");
        Feedback.AppendTelemetry(ForceChannels,Input,Turn,Percent,Torque);
        ForceChannels.Appendf(TEXT(",%.5f,%d"),RequestTorque,int32(Ok));
    }
    if (!Ok) {
        HandleForceLoss(Car,Result);
    } else {
        PeakForce=FMath::Max(PeakForce,FMath::Abs(Torque));
    }
}

void FWinWheel::HandleForceLoss(ACarPawn& Car, EWheelForceResult Result)
{
    Feedback={};
    LastForceTime=0;
    if (Result==EWheelForceResult::Interrupted) {
        // Drop this frame. Reacquire on the next foreground read with fresh
        // input and the same pedal and button safeguards as a disconnect.
        Process(Car,true,false,FWheelSample{});
        return;
    }
    Devices->Release();
    ForceFailed=true;
}

void FWinWheel::Process(ACarPawn& Car, bool Human, bool Available, const FWheelSample& Reading)
{
    Previous=Sample;
    Sample=Reading;
    if (!Available) {
        if (Connected) {
            Devices->Release();
            NextScan=0;
            Listening=-1;
            Step=EStep::Idle;
            Draft=Saved;
            Message.Reset();
        }
        Armed=false;
    } else if (!Connected) {
        // Ignore held buttons on focus return or reconnection.
        Previous=Reading;
    }
    Connected=Available;
    if (Panel && Connected && Listening>=0) {
        for (int32 B=0; B<128; ++B) {
            if (!Sample.Buttons[B] || Previous.Buttons[B]) continue;
            for (int32& Binding : Draft.Buttons) if (Binding==B) Binding=-1;
            Draft.Buttons[Listening]=B;
            Listening=-1;
            break;
        }
    }
    const float Dead=Saved.PedalDead*.01f;
    const float Gas=Saved.Gas.Pedal(Sample,Dead);
    const float Brake=FMath::Min(1.f,Saved.Brake.Pedal(Sample,Dead)*100.f/Saved.BrakePercent);
    // Never reapply a depressed accelerator when the window regains focus.
    if (Connected && Enabled && Gas<=.01f) Armed=true;
    const bool UseWheel=Connected && Enabled && Human && !Panel;
    const int32 Lever=Saved.Buttons[FWheelProfile::Handbrake];
    if (Car.bWheelHandbrakeHeld && (!UseWheel || Lever<0 || !Sample.Buttons[Lever])) {
        Car.bWheelHandbrakeHeld=false;
        const auto* PC=Cast<APlayerController>(Car.GetController());
        if (!PC || !PC->IsInputKeyDown(EKeys::SpaceBar)) Car.HandbrakeOff();
    }
    if (!UseWheel) {
        if (Driving) {
            Car.Movement()->SteeringInputRate.InputCurveFunction=
                GetDefault<UChaosWheeledVehicleMovementComponent>()->SteeringInputRate.InputCurveFunction;
            Car.AcceleratorPedal=Car.BrakePedal=0;
            if (Human || Car.bControllerMenuOpen) Car.SetControls(0,0,0);
        }
        Driving=false;
        return;
    }
    Driving=true;
    auto* Movement=Car.Movement();
    Movement->SteeringInputRate.InputCurveFunction=EInputFunctionType::LinearFunction;
    Car.bPedalReverse=false;
    Car.AcceleratorPedal=Armed ? Gas : 0;
    Car.BrakePedal=Brake;
    // The sequential gearbox has no clutch simulation. Use the optional
    // pedal as a progressive throttle cut only in manual mode.
    const float Clutch=Movement->GetUseAutoGears() ? 0.f : Saved.Clutch.Pedal(Sample,Dead);
    Car.SetControls(Car.AcceleratorPedal*(1.f-Clutch),Brake,Saved.Turn(Sample));
    auto Pressed=[&](int32 Action) {
        const int32 B=Saved.Buttons[Action];
        return B>=0 && Sample.Buttons[B] && !Previous.Buttons[B];
    };
    if (Pressed(FWheelProfile::Restart)) Car.ResetCar();
    else if (Pressed(FWheelProfile::Rejoin) && (Car.HillCourse || Car.OnRally())) Car.RecoverHillClimb();
    else if (Pressed(FWheelProfile::Reverse)) Car.ReverseToggle();
    else if (Pressed(FWheelProfile::Up)) Car.ShiftUp();
    else if (Pressed(FWheelProfile::Down)) Car.ShiftDown();
    if (Pressed(FWheelProfile::Camera)) Car.ToggleCockpit();
    if (Pressed(FWheelProfile::Handbrake)) {
        Car.bWheelHandbrakeHeld=true;
        Car.HandbrakeOn();
    }
}

void FWinWheel::Navigate(ACarPawn& Car, FKey Key)
{
    if (!Panel) return;
    if (Key==EKeys::Escape || Key==EKeys::F2 || Key==EKeys::Gamepad_FaceButton_Right ||
        Key==EKeys::Gamepad_Special_Right) { Close(); return; }
    const int32 Count=Navigation.Num();
    if (!Count) return;
    const int32 Current=Navigation.IndexOfByKey(Focus);
    if (Current==INDEX_NONE) { Focus=TEXT("Back"); return; }
    if (Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom) {
        Click(Car,Focus);
        return;
    }
    const bool Next=Key==EKeys::Down || Key==EKeys::Right ||
        Key==EKeys::Gamepad_DPad_Down || Key==EKeys::Gamepad_DPad_Right;
    const bool Prev=Key==EKeys::Up || Key==EKeys::Left ||
        Key==EKeys::Gamepad_DPad_Up || Key==EKeys::Gamepad_DPad_Left;
    if (Next || Prev) Focus=Navigation[(Current+(Next ? 1 : Count-1))%Count];
}

bool FWinWheel::Click(ACarPawn& Car, FName Name)
{
    if (Name==TEXT("WinWheelOpen")) { Car.ToggleWheelPanel(); return true; }
    if (!Panel) return false;
    // A click may change the available actions. Require a new draw before another activation.
    if (Navigation.Contains(Name)) Focus=Name;
    Navigation.Reset();
    const FString Key=Name.ToString();
    if (Name==TEXT("Back")) Close();
    else if (Name==TEXT("Off")) { if (Commit(false)) { Close(); Car.RecordControlChange(); } }
    else if (Name==TEXT("Scan")) { Scan(); Select(WheelId,PedalId); }
    else if ((Name==TEXT("Wheel") || Name==TEXT("Pedals")) && Devices->List.Num()) {
        const bool Wheel=Name==TEXT("Wheel");
        TArray<FString> Ids;
        if (!Wheel) Ids.Add(FString());
        for (const auto& Item : Devices->List)
            if (Wheel || Item.Id!=WheelId) Ids.Add(Item.Id);
        const FString Next=Ids[(Ids.Find(Wheel ? WheelId : PedalId)+1)%Ids.Num()];
        if (Wheel) Select(Next,FString());
        else Select(WheelId,Next);
    } else if (Name==TEXT("Start") && Connected) {
        Message.Reset();
        Draft.ForcePercent=0;
        Draft.Feel={};
        Draft.InvertForce=false;
        Listening=-1;
        Step=EStep::Rest;
    } else if (Name==TEXT("Capture")) Capture();
    else if (Name==TEXT("Skip") && Step==EStep::Clutch) Step=EStep::Idle;
    else if (Name==TEXT("Cancel")) {
        Draft=Saved;
        Listening=-1;
        Step=EStep::Idle;
        Message.Reset();
    } else if (Name==TEXT("Save")) { if (Commit(true)) { Close(); Car.RecordControlChange(); } }
    else if (Connected && Step==EStep::Idle) {
        for (int32 I=0; I<FWheelProfile::Count; ++I) {
            if (Key==FString::Printf(TEXT("Bind%d"),I)) Listening=Listening==I ? -1 : I;
            if (Key==FString::Printf(TEXT("Clear%d"),I)) { Draft.Buttons[I]=-1; Listening=-1; }
        }
        auto Adjust=[&](const TCHAR* Id,int32& Value,int32 Min,int32 Max,int32 Stride) {
            if (Key==FString(Id)+TEXT("Plus")) Value=FMath::Min(Max,Value+Stride);
            if (Key==FString(Id)+TEXT("Minus")) Value=FMath::Max(Min,Value-Stride);
        };
        Adjust(TEXT("Steer"),Draft.SteeringDead,0,20,1);
        Adjust(TEXT("Dead"),Draft.PedalDead,0,20,1);
        Adjust(TEXT("Lock"),Draft.LockPercent,30,100,5);
        Adjust(TEXT("Pressure"),Draft.BrakePercent,25,100,5);
        if (Devices->IsG920(WheelId) && Draft.Steering.Axis==0) {
            Adjust(TEXT("Force"),Draft.ForcePercent,0,FWheelForce::MaxPercent,5);
            Adjust(TEXT("Weight"),Draft.Feel.Weight,100,200,25);
            Adjust(TEXT("Road"),Draft.Feel.Road,0,100,10);
            if (Name==TEXT("Invert") && Draft.ForcePercent>0) Draft.InvertForce=!Draft.InvertForce;
        }
        if (Name==TEXT("NoForce")) Draft.ForcePercent=0;
    }
    return true;
}
