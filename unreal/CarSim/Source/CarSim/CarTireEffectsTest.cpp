#include "CarLab.h"
#include "CarTireEffects.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UnrealClient.h"

// Real, rendered Chaos contacts. Use -CarTest=tire_effects for stills in
// Saved/Screenshots or add -TireFrames to record the complete sequences.
void ACarLabGameMode::TickTireEffectsTest(ACarPawn* C)
{
    enum { PowerTurn, ABSStop, Lockup, Corner, Grass, Gravel, Soil, Snow, Ice };
    struct FCase { const TCHAR* Name; float Speed, Yaw, SampleTime, Duration; };
    static constexpr FCase Cases[]={
        {TEXT("power_turn"),0,-35,5.6f,8.1f},
        {TEXT("abs_stop"),2250,-27,1.5f,3.8f},
        // Include the full 1.35 s maximum smoke lifetime after the stop.
        {TEXT("lockup"),2250,-27,1.5f,5.4f},
        {TEXT("corner"),2300,-17,1.15f,2.1f},
        {TEXT("grass"),1550,-27,.85f,2.2f},
        {TEXT("gravel"),1550,0,.35f,1.55f},
        {TEXT("soil_slide"),1700,-25,1.18f,6.5f},
        {TEXT("snow_slide"),1700,-25,1.18f,6.5f},
        {TEXT("ice_patch"),800,0,.35f,.55f}
    };
    const FCase& Scene=Cases[WorkflowStage];
    static const bool Frames=FParse::Param(FCommandLine::Get(),TEXT("TireFrames"));
    const bool BrakeTest=WorkflowStage==ABSStop || WorkflowStage==Lockup;
    auto* FX=C->FindComponentByClass<UCarTireEffects>();
    if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& Report=*WorkflowReference;
    auto Finish=[&](bool Passed) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    if (!FX) {
        Report.SetStringField(TEXT("error"),TEXT("Tire effects require rendering"));
        Finish(false);
        return;
    }
    auto Marks=[&]() { return TInlineComponentArray<UDecalComponent*>(C).Num(); };
    if (!bBenchTestStarted) {
        if (auto* HUD=GetWorld()->GetFirstPlayerController()->GetHUD()) HUD->bShowHUD=false;
        C->bShowForces=false;
        C->DriverAids.ABS=WorkflowStage==Lockup ? ECarAssist::Off : ECarAssist::High;
        if (WorkflowStage>=Soil) {
            C->TireType=ECarTire::Dirt;
            C->DriveView=ECarDriveView::Chase;
            C->StartDirtPad(WorkflowStage!=Soil);
            if(!C->DirtSite){Finish(false);return;}
            const FVector Start=WorkflowStage==Ice ? FVector(-12800,10500,15) : FVector(-16000,7300,15);
            C->SetActorLocation(C->DirtSite->GetActorLocation()+Start,false,nullptr,ETeleportType::TeleportPhysics);
        } else if (WorkflowStage==Gravel) {
            C->DriveHillClimb();
            if (!C->HillCourse) { Finish(false); return; }
            const auto& Course=*C->HillCourse;
            const int32 I=FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM);
            FTransform Pose=Course.Grid(I);
            Pose.AddToTranslation(274.*Pose.GetUnitAxis(EAxis::Y));
            C->SetActorTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
            C->Hill.Segment=I;
            C->Hill.HoldingGrid=false;
        } else {
            C->DrivePad();
            if (WorkflowStage==Grass)
                C->SetActorLocation(FVector(-8000,14000,15),false,nullptr,ETeleportType::TeleportPhysics);
        }
        if (Marks() || FX->ActiveParticles()) {
            Report.SetStringField(TEXT("error"),TEXT("Tire effects survived reset"));
            Finish(false);
            return;
        }
        // Include the pavement behind the car without changing the driving cameras.
        auto& Boom=*C->CameraBoom;
        Boom.bInheritYaw=WorkflowStage!=PowerTurn;
        if(WorkflowStage<Soil) {
            Boom.TargetArmLength=C->HillCourse ? 760 : WorkflowStage==PowerTurn ? 1450 : 1050;
            Boom.SetRelativeLocation(FVector(WorkflowStage==PowerTurn ? 0 : -155,0,70));
            Boom.SetRelativeRotation(FRotator(WorkflowStage==PowerTurn ? -60 : -31,Scene.Yaw,0));
        }
        Elapsed=-1.35f;
        bBenchTestStarted=true;
        return;
    }

    const float Previous=Elapsed-GetWorld()->GetDeltaSeconds();
    auto Crossed=[&](float Time) { return Previous<Time && Elapsed>=Time; };
    auto* M=C->Movement();
    // Bleed off the automatic standstill brake before injecting road speed.
    if ((WorkflowStage==Gravel || BrakeTest) && Crossed(-.35f)) C->SetControls(.15f,0,0);
    if(WorkflowStage>=Soil && Elapsed>=0) {
        if(WorkflowStage!=Ice && Crossed(.39f) && !Frames)
            FScreenshotRequest::RequestScreenshot(FString(Scene.Name)+TEXT("_chase.png"),false,false);
        if(Crossed(.5f)) {
            C->DriveView=ECarDriveView::Overhead;
            C->ApplyCameraView();
            auto& Boom=*C->CameraBoom;
            Boom.TargetArmLength=1050;
            Boom.SetRelativeLocation(FVector(-160,0,60));
            Boom.SetRelativeRotation(FRotator(-14,Scene.Yaw,0));
        }
        const bool Turn=WorkflowStage!=Ice && Elapsed>.12f && Elapsed<1.7f;
        C->SetControls(Elapsed<.48f?.38f:0.f,Elapsed>1.7f?1.f:0.f,Turn?.93f:0.f);
        if(Turn && Elapsed>.47f && Elapsed<1.15f)C->HandbrakeOn();else C->HandbrakeOff();
        if(Crossed(1.7f)) {
            C->CameraBoom->TargetArmLength=1850;
            C->CameraBoom->SetRelativeLocation(FVector(-530,0,60));
            C->CameraBoom->SetRelativeRotation(FRotator(-44,-18,0));
        }
    }
    if (Crossed(0)) {
        if (WorkflowStage==PowerTurn) {
            Report.SetBoolField(TEXT("quiet_at_rest"),!Marks() && !FX->ActiveParticles());
            C->SetControls(1,0,1);
        } else {
            FVector Velocity=C->GetActorForwardVector()*Scene.Speed;
            if (WorkflowStage==Gravel) Velocity+=C->GetActorRightVector()*90.;
            C->GetMesh()->SetPhysicsLinearVelocity(Velocity);
            if (BrakeTest) C->SetControls(0,0,0);
            if (WorkflowStage==Corner) C->SetControls(0,0,1);
        }
    }
    if (BrakeTest && Crossed(.65f)) {
        if (WorkflowStage==Lockup) Report.SetBoolField(TEXT("quiet_rolling"),!Marks() && !FX->ActiveParticles());
        C->SetControls(0,1,0);
    }
    if (WorkflowStage==PowerTurn && Crossed(6.f)) C->SetControls(.68f,0,0);
    // The right front reaches soil while the rear still crosses the gravel strip.
    if (WorkflowStage==Gravel && Crossed(.1f)) {
        bool Split=true;
        for (int32 I=0; I<4; ++I) {
            const auto& W=M->GetWheelState(I);
            const auto* Surface=W.PhysMaterial.Get();
            Report.SetStringField(FString::Printf(TEXT("surface_%d"),I),GetNameSafe(Surface));
            const bool Loose=Surface && (Surface->GetFName()==TEXT("PM_LooseGravel") ||
                Surface->GetFName()==TEXT("PM_OffRoad"));
            Split&=W.bInContact && Surface && Loose==(I%2==1);
        }
        Report.SetBoolField(TEXT("right_wheels_on_shoulder"),Split);
    }
    if (Crossed(Scene.SampleTime)) {
        Report.SetNumberField(FString(Scene.Name)+TEXT("_marks"),Marks());
        Report.SetNumberField(FString(Scene.Name)+TEXT("_particles"),FX->ActiveParticles());
    }
    if (Frames && Elapsed>=0)
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s_%06llu.png"),Scene.Name,GFrameCounter),false,false);
    else if (!Frames && (Crossed(Scene.SampleTime) || Crossed(Scene.Duration-.1f)))
        FScreenshotRequest::RequestScreenshot(FString(Scene.Name)+(Elapsed<Scene.Duration-.15f ? TEXT(".png") : TEXT("_end.png")),false,false);
    if (Elapsed<Scene.Duration) return;
    if(WorkflowStage==Soil || WorkflowStage==Snow)
        Report.SetNumberField(FString(Scene.Name)+TEXT("_remaining_marks"),Marks());
    if (WorkflowStage==Lockup)
        Report.SetBoolField(TEXT("smoke_clears"),!FX->ActiveParticles() && Marks()>0);
    bBenchTestStarted=false;
    if (++WorkflowStage==UE_ARRAY_COUNT(Cases)) {
        Finish(Report.GetBoolField(TEXT("quiet_at_rest")) && Report.GetBoolField(TEXT("quiet_rolling")) &&
            Report.GetBoolField(TEXT("smoke_clears")) && Report.GetBoolField(TEXT("right_wheels_on_shoulder")) &&
            Report.GetNumberField(TEXT("power_turn_marks"))>0 && Report.GetNumberField(TEXT("power_turn_particles"))>0 &&
            Report.GetNumberField(TEXT("abs_stop_marks"))==0 && Report.GetNumberField(TEXT("abs_stop_particles"))==0 &&
            Report.GetNumberField(TEXT("lockup_marks"))>0 && Report.GetNumberField(TEXT("lockup_particles"))>0 &&
            Report.GetNumberField(TEXT("corner_marks"))>0 && Report.GetNumberField(TEXT("grass_marks"))==0 &&
            Report.GetNumberField(TEXT("grass_particles"))>0 && Report.GetNumberField(TEXT("gravel_marks"))>0 &&
            Report.GetNumberField(TEXT("soil_slide_marks"))>20 && Report.GetNumberField(TEXT("soil_slide_particles"))>100 &&
            Report.GetNumberField(TEXT("snow_slide_marks"))>20 && Report.GetNumberField(TEXT("snow_slide_particles"))>100 &&
            Report.GetNumberField(TEXT("soil_slide_remaining_marks"))>=Report.GetNumberField(TEXT("soil_slide_marks")) &&
            Report.GetNumberField(TEXT("snow_slide_remaining_marks"))>=Report.GetNumberField(TEXT("snow_slide_marks")) &&
            Report.GetNumberField(TEXT("ice_patch_marks"))==0 && Report.GetNumberField(TEXT("ice_patch_particles"))==0 &&
            Report.GetNumberField(TEXT("gravel_particles"))>0);
    }
}
