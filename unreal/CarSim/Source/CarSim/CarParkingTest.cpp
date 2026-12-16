#include "CarLab.h"
#include "Components/StaticMeshComponent.h"
#include "CarGamepadTest.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InputComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"

void ACarLabGameMode::TickHillReverseTest(ACarPawn* C)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* Client=GetWorld()->GetGameViewport();
    auto* Viewport=Client ? Client->GetGameViewport() : nullptr;
    auto* M=C->Movement();
    auto Finish=[&](bool Passed) {
        bWroteReport=true;
        WorkflowReference->SetNumberField(TEXT("step"),WorkflowStage);
        WorkflowReference->SetNumberField(TEXT("gear"),M->GetCurrentGear());
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->bHillSequential=true;
        C->DriveHillClimb();
        if (!C->IsRaceHill()) { Finish(false); return; }
        Elapsed=0;
    }
    if (Elapsed<1.5f) return;
    if (!PC || !PC->PlayerInput || !C->InputComponent || !Viewport || Elapsed>12.f ||
        M->GetUseAutoGears() || C->bPedalReverse) { Finish(false); return; }
    auto Input=[&](float Brake,float Throttle,float Stick) {
        TGuardValue<bool> Human(C->bTestMode,false);
        CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_LeftTriggerAxis,Brake);
        CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_RightTriggerAxis,Throttle);
        CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_RightY,Stick);
        PC->PlayerInput->ProcessInputStack({C->InputComponent},GetWorld()->GetDeltaSeconds(),false);
    };
    const float Speed=M->GetForwardSpeed();
    switch (WorkflowStage) {
    case 0:
        Input(0,0,CarGamepadTest::StickForward);
        if (M->GetTargetGear()!=1) { Finish(false); return; }
        Input(1,0,0);
        Input(1,0,CarGamepadTest::StickForward);
        if (M->GetTargetGear()!=-1) { Finish(false); return; }
        WorkflowStage=1;
        break;
    case 1:
        Input(0,.45f,0);
        if (Speed<-250.f) {
            WorkflowReference->SetNumberField(TEXT("reverse_kmh"),Speed*.036);
            WorkflowStage=2;
        }
        break;
    case 2:
        // A request while rolling must not queue a direction change at rest.
        Input(1,0,CarGamepadTest::StickBack);
        if (M->GetTargetGear()!=-1) { Finish(false); return; }
        if (C->GetVelocity().Size2D()<15.) {
            WorkflowReference->SetBoolField(TEXT("moving_upshift_blocked"),true);
            Input(1,0,0);
            Input(1,0,CarGamepadTest::StickBack);
            if (M->GetTargetGear()!=1) { Finish(false); return; }
            WorkflowStage=3;
        }
        break;
    case 3:
        Input(0,.5f,0);
        if (Speed>250.f) {
            WorkflowReference->SetNumberField(TEXT("forward_kmh"),Speed*.036);
            Input(1,0,CarGamepadTest::StickForward);
            Finish(!C->bReverse && M->GetCurrentGear()==1 && M->GetTargetGear()==1);
        }
        break;
    }
}

void ACarLabGameMode::TickReverseDriveTest(ACarPawn* C)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerInput || !C->InputComponent) return;
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->DrivePad();
        DriveStart=C->GetActorLocation();
        Elapsed=0.f;
    }
    if (Elapsed<1.f) return;
    const float Speed=C->Movement()->GetForwardSpeed();
    auto Fail=[&]() { bWroteReport=true; WriteLabTest(TestName,WorkflowReference.ToSharedRef(),false); };
    auto Key=[&](FKey K, EInputEvent Event) {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Event,Event==IE_Released?0.:1.,1));
    };
    TGuardValue<bool> Human(C->bTestMode,false);
    // Back up with LT, brake to a stop with RT, then drive forward on the same trigger.
    if (WorkflowStage==0 && Speed < -250.f && C->GetActorLocation().X<DriveStart.X-180.) {
        WorkflowReference->SetNumberField(TEXT("reverse_speed_kmh"),Speed*.036);
        if (C->Movement()->GetCurrentGear()!=-1) { Fail(); return; }
        WorkflowStage=1;
    } else if (WorkflowStage==1 && Speed>450.f) {
        WorkflowReference->SetNumberField(TEXT("forward_speed_kmh"),Speed*.036);
        WorkflowStage=2;
    } else if (WorkflowStage==2 && FMath::Abs(Speed)<12.f) {
        WorkflowStage=3;
        TimingWait=Elapsed;
    } else if (WorkflowStage==3 && Elapsed-TimingWait>.7f) {
        const bool HeldBrake=!C->bReverse && C->Brake>.8f && FMath::Abs(Speed)<20.f;
        WorkflowReference->SetBoolField(TEXT("holding_brake_keeps_first"),HeldBrake);
        if (!HeldBrake) { Fail(); return; }
        Key(EKeys::Q,IE_Pressed);
        Key(EKeys::W,IE_Pressed);
        WorkflowStage=4;
    } else if (WorkflowStage==4 && Speed < -220.f) {
        WorkflowReference->SetNumberField(TEXT("selector_reverse_kmh"),Speed*.036);
        Key(EKeys::W,IE_Released);
        Key(EKeys::Q,IE_Released);
        const bool InReverse=C->Movement()->GetCurrentGear()==-1 && !C->bPedalReverse;
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),InReverse);
        return;
    }
    if (Elapsed>15.f) { Fail(); return; }
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,WorkflowStage==1 || WorkflowStage==4?0.:1.,1));
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightTriggerAxis,IE_Axis,WorkflowStage==1?1.:0.,1));
    PC->PlayerInput->ProcessInputStack({C->InputComponent},GetWorld()->GetDeltaSeconds(),false);
}

void ACarLabGameMode::TickHillParkingTest(ACarPawn* C)
{
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->DriveHillClimb();
        Elapsed=0.f;
    }
    auto Finish=[&](bool Passed) { bWroteReport=true; WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed); };
    if (!C->HillCourse) { Finish(false); return; }
    if (WorkflowStage==0 && Elapsed<.5f) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SummitSurface),false,C);
    Query.bReturnPhysicalMaterial=true;
    // The surveyed coordinates are east/north metres in the source mountain frame.
    auto Surface=[&](FVector2D M) {
        const FVector P=C->HillCourse->GetActorTransform().TransformPosition(FVector(100.*M.X,-100.*M.Y,190000.));
        FHitResult Hit;
        GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,7000),P-FVector(0,0,7000),ECC_WorldDynamic,Query);
        return Hit;
    };
    if (WorkflowStage==0) {
        UStaticMeshComponent* Lot=nullptr;
        for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
            if (It->GetLevel()==C->HillCourse->GetLevel() && It->ActorHasTag(TEXT("HillSummitParking")))
                Lot=It->GetStaticMeshComponent();
        if (!Lot) { Finish(false); return; }
        const FBox Bounds=Lot->Bounds.GetBox();
        int32 Covered=0, Buried=0;
        for (double X=Bounds.Min.X+50; X<Bounds.Max.X; X+=100.)
            for (double Y=Bounds.Min.Y+50; Y<Bounds.Max.Y; Y+=100.) {
                const FVector Top(X,Y,Bounds.Max.Z+600.), Bottom(X,Y,Bounds.Min.Z-600.);
                FHitResult Pavement, WorldHit;
                if (!Lot->LineTraceComponent(Pavement,Top,Bottom,Query)) continue;
                ++Covered;
                if (!GetWorld()->LineTraceSingleByChannel(WorldHit,Top,Bottom,ECC_WorldDynamic,Query)
                    || WorldHit.ImpactPoint.Z>Pavement.ImpactPoint.Z+2.) {
                    if (Buried<4) UE_LOG(LogTemp,Warning,TEXT("Obstruction over summit pavement at %s, clearance error %.1f cm"),
                        *Pavement.ImpactPoint.ToString(),WorldHit.ImpactPoint.Z-Pavement.ImpactPoint.Z);
                    ++Buried;
                }
            }
        WorkflowReference->SetNumberField(TEXT("parking_grid_hits"),Covered);
        WorkflowReference->SetNumberField(TEXT("obstructed_grid_hits"),Buried);
        const TArray<TArray<FVector2D>> Aisles={
            {{61,-99},{49,-106},{32,-119},{8,-135},{-10,-140}},
            {{87,-112},{79,-121},{51,-143},{14,-165},{-16,-180}},
            {{98,-102},{95,-92},{108,-71},{122,-45},{130,-22}},
            {{8,-76.5},{2,-81.5},{-8,-86.5},{-13,-87.5}}};
        int32 Samples=0, Misses=0;
        for (const auto& Path:Aisles)
            for (int32 I=1; I<Path.Num(); ++I) {
                const FVector2D D=Path[I]-Path[I-1], Along=D.GetSafeNormal();
                for (int32 J=0; J<=FMath::CeilToInt(D.Size()); ++J)
                    for (double Offset:{-1.,0.,1.}) {
                        const auto Hit=Surface(Path[I-1]+Along*FMath::Min(double(J),D.Size())+FVector2D(-Along.Y,Along.X)*Offset);
                        ++Samples;
                        if (!Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("HillSummitParking")) ||
                            !Hit.PhysMaterial.IsValid() || Hit.PhysMaterial->Friction<.65f) ++Misses;
                    }
            }
        const auto Dirt=Surface({36,-134});
        const double Mu=Dirt.PhysMaterial.IsValid()?Dirt.PhysMaterial->Friction:-1.;
        WorkflowReference->SetNumberField(TEXT("parking_probes"),Samples);
        WorkflowReference->SetNumberField(TEXT("parking_misses"),Misses);
        WorkflowReference->SetNumberField(TEXT("adjacent_terrain_mu"),Mu);
        if (Misses || Buried || Covered<1000 || !FMath::IsNearlyEqual(Mu,.23,.001)) { Finish(false); return; }
        const auto Start=Surface({98,-107});
        if (!Start.GetActor() || !Start.GetActor()->ActorHasTag(TEXT("HillRoad"))) { Finish(false); return; }
        DriveStart=Start.ImpactPoint;
        C->SetActorLocationAndRotation(DriveStart+FVector(0,0,16),FRotator(0,-90,0),false,nullptr,ETeleportType::TeleportPhysics);
        C->Hill.HoldingGrid=false;
        C->Hill.Finished=true;
        C->Hill.Time=600.;
        Elapsed=0.f;
        WorkflowStage=1;
    }
    C->SetControls(Elapsed>1.f?.45f:0.f,Elapsed<1.f?1.f:0.f,0.f);
    const FVector P=C->GetActorLocation();
    if (Elapsed>10.f) { Finish(false); return; }
    if (DriveStart.Y-P.Y<1500.) return;
    int32 OnLot=0;
    for (int I=0; I<4; ++I) {
        const auto& Wheel=C->Movement()->GetWheelState(I);
        if (!Wheel.bInContact) continue;
        const FVector Local=C->HillCourse->GetActorTransform().InverseTransformPosition(Wheel.ContactPoint);
        const auto Hit=Surface({Local.X*.01,-Local.Y*.01});
        if (Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("HillSummitParking"))) ++OnLot;
    }
    WorkflowReference->SetNumberField(TEXT("wheels_on_parking"),OnLot);
    WorkflowReference->SetNumberField(TEXT("drive_from_road_m"),(DriveStart.Y-P.Y)*.01);
    Finish(OnLot==4 && C->Hill.Time==600.);
}
