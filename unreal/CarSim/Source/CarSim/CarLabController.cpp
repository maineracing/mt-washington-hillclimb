#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"

bool ACarPawn::IsHumanDriving() const
{
    return !bSetupOpen && !bControllerMenuOpen && !bBenchRunning && !IsAIDriving()
        && !Tour.Active && !Study.Active() && !SpringComparison.Active;
}

void ACarPawn::ShiftGear(int32 Direction)
{
    if (!IsHumanDriving()) return;
    auto* M = Movement();
    const int32 Gear = M->GetCurrentGear();
    // Cross directly between 1 and R only with a deliberate brake-held
    // shift. Use ground speed so sliding sideways cannot count as stopped.
    if (HillCourse && !M->GetUseAutoGears() && Gear==M->GetTargetGear() &&
        ((Gear==1 && !bReverse && Direction<0) || (Gear==-1 && bReverse && Direction>0))) {
        if (BrakePedal>=.20f && AcceleratorPedal<.05f && GetVelocity().Size2D()<35.)
            ReverseToggle();
        return;
    }
    if (bReverse) return;
    const int32 Next = Gear + Direction;
    const auto& Ratios = M->TransmissionSetup.ForwardGearRatios;
    if (!Ratios.IsValidIndex(Gear - 1) || !Ratios.IsValidIndex(Next - 1)) return;
    if (!M->GetUseAutoGears() && M->GetTargetGear() != Gear) return;
    if (Direction < 0 && M->GetEngineRotationSpeed() * Ratios[Next-1] / Ratios[Gear-1] > M->EngineSetup.MaxRPM) return;
    // Chaos' automatic shifts can leave the game-thread request at its old gear.
    if (M->GetUseAutoGears()) M->SetTargetGear(Gear, true);
    M->SetUseAutomaticGears(false);
    M->SetTargetGear(Next, false);
}

void ACarPawn::ToggleTransmission()
{
    const bool Garage=bSetupOpen && !bHistoryOpen && !bControllerMenuOpen;
    if (!Garage && !IsHumanDriving()) return;
    auto* M=Movement();
    if (!Garage && !HillCourse) {
        M->SetUseAutomaticGears(true);
        return;
    }
    // Keep the selected launch mode separate from a temporary stick or keyboard shift.
    const bool Sequential=Garage ? !bHillSequential : M->GetUseAutoGears();
    if (!Garage) {
        if (Sequential) {
            // Do not latch the automatic brake-to-reverse pedal mapping, or
            // lock the gearbox in neutral during an automatic shift.
            if (bPedalReverse) return;
            const int32 Gear=Hill.HoldingGrid && !bReverse ? 1 : M->GetCurrentGear();
            if (Gear==0) return;
            M->SetTargetGear(Gear,true);
        }
        M->SetUseAutomaticGears(!Sequential);
    }
    bHillSequential=Sequential;
    RecordControlChange();
    // Input tests temporarily clear bTestMode to exercise the real handlers.
    FString Test;
    if (!FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test)) {
        GConfig->SetBool(TEXT("VehicleLab.HillClimb"),TEXT("Sequential"),Sequential,GGameUserSettingsIni);
        GConfig->Flush(false,GGameUserSettingsIni);
    }
}

void ACarPawn::GearStickInput(float Value)
{
    if (bTestMode) return;
    // Axis values already include the stick dead zone. Latch even a rejected
    // request so a held stick cannot shift after leaving a menu or a gear change.
    if (FMath::Abs(Value)<.20f) bGearStickHeld=false;
    if (bGearStickHeld || FMath::Abs(Value)<.60f) return;
    bGearStickHeld=true;
    ShiftGear(Value>0.f ? 1 : -1);
}

void ACarPawn::UpdateGripFeedback(float Delta)
{
    const auto* M = Movement();
    FVector2f Target = FVector2f::ZeroVector;
    const float Speed = GetVelocity().Size2D();
    const float Moving = FMath::Clamp((Speed - 180.f) / 450.f, 0.f, 1.f);
    for (int32 I = 0; !bSetupOpen && I < FMath::Min(4, M->Wheels.Num()); ++I)
    {
        const auto& Wheel = M->GetWheelState(I);
        if (!Wheel.bIsValid || !Wheel.bInContact || Wheel.SpringForce <= 0.f) continue;
        const float Angle = FMath::Abs(FMath::RadiansToDegrees(Wheel.SlipAngle));
        const float EarlyScrub = .48f * Moving * FMath::Clamp((Angle - 1.5f) / 5.5f, 0.f, 1.f);
        const float SlipSpeed = FMath::Max(FMath::Abs(Wheel.SkidMagnitude), FMath::Abs(Wheel.SlipMagnitude));
        const float Sliding = FMath::Clamp((SlipSpeed - 25.f) / 345.f, 0.f, 1.f);
        Target[I/2] = FMath::Max3(Target[I/2], EarlyScrub, Sliding);
    }
    for (int32 Axle = 0; Axle < 2; ++Axle)
    {
        const float Time = Target[Axle] > AxleScrub[Axle] ? .045f : .12f;
        AxleScrub[Axle] = FMath::Lerp(AxleScrub[Axle], Target[Axle], 1.f - FMath::Exp(-Delta / Time));
    }
    if (auto* PC = Cast<APlayerController>(GetController()); PC && PC->IsLocalController())
    {
        const float Strength = IsHumanDriving() ? FMath::Max(AxleScrub.X, AxleScrub.Y) : 0.f;
        if (Strength > .06f)
        {
            // Short renewable effects also expire if the player loses possession.
            const bool Rear = AxleScrub.Y >= .8f * Strength;
            const bool Front = AxleScrub.X >= .8f * Strength;
            GripRumbleHandle = PC->PlayDynamicForceFeedback(.55f * Strength, .14f, Rear, Front, Rear, Front,
                EDynamicForceFeedbackAction::Start, GripRumbleHandle);
        }
        else if (GripRumbleHandle)
        {
            GripRumbleHandle = PC->PlayDynamicForceFeedback(0.f, 0.f, true, true, true, true,
                EDynamicForceFeedbackAction::Stop, GripRumbleHandle);
        }
    }
}

void ACarPawn::ToggleCockpit()
{
    if (!IsHumanDriving()) return;
    DriveView = DriveView == ECarDriveView::Cockpit ? ECarDriveView::Chase : ECarDriveView::Cockpit;
    ApplyCameraView();
}

void ACarPawn::ControllerRightStick()
{
    if (bControllerMenuOpen) return;
    if (bSetupOpen || bHistoryOpen) NextSetupSlot();
    else ToggleCockpit();
}

void ACarPawn::ControllerTop(){
    if(bControllerMenuOpen || bHistoryOpen)return;
    if(bSetupOpen)DriveHillClimb();
    else CameraToggle();
}

void ACarPawn::ControllerUp(){
    if(bControllerMenuOpen)ControllerMenuStep(-1);
    else if(bSetupOpen)SetupUp();
    else if(HillCourse || OnRally())RecoverHillClimb();
}

void ACarPawn::ControllerMenuStep(int32 Direction){
    if(!bControllerMenuOpen){
        ControllerMenuSelection=bHistoryOpen?5:bSetupOpen?0:CircuitDriver==ECarCircuitDriver::Limit?4:IsAIDriving()?3:1;
        bControllerMenuOpen=true;
    }
    ControllerMenuSelection=(ControllerMenuSelection+Direction+ControllerMenuCount)%ControllerMenuCount;
}

void ACarPawn::ControllerAccept(){
    if(bControllerMenuOpen){
        static const FName Items[]={TEXT("MenuGarage"),TEXT("MenuTracks"),TEXT("MenuControls"),TEXT("MenuAI"),TEXT("MenuLimit"),TEXT("MenuHistory"),TEXT("MenuTires"),TEXT("MenuTelemetry"),TEXT("MenuCockpit"),TEXT("MenuExit")};
        static_assert(UE_ARRAY_COUNT(Items)==ControllerMenuCount);
        MenuAction(Items[FMath::Clamp(ControllerMenuSelection,0,ControllerMenuCount-1)]);
    }else if(bHistoryOpen)ToggleBenchTrace();
    else if(bSetupOpen)DriveTrack();
    else if(!IsAIDriving()&&!bBenchRunning){bControllerHandbrakeHeld=true;HandbrakeOn();}
}

void ACarPawn::ControllerRelease(){
    bControllerHandbrakeHeld=false;
    // Releasing A must not release a handbrake still held on the keyboard.
    const auto* PC=Cast<APlayerController>(GetController());
    if(PC&&PC->IsInputKeyDown(EKeys::SpaceBar))HandbrakeOn();else HandbrakeOff();
}

void ACarPawn::ControllerBack(){
    if(bControllerMenuOpen){bControllerMenuOpen=false;return;}
    if(bBenchRunning){OpenGarage();return;}
    if(bHistoryOpen){
        if(bTraceOpen)ToggleBenchTrace();else SetupToggle();
        return;
    }
    if(!bSetupOpen)ReverseToggle();
}
