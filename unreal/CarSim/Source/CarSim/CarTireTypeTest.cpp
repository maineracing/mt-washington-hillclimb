#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

// Brake on the opening straight of each course. Measure between fixed speed
// crossings so the throttle ramp and the exact frame of brake onset drop out.
void ACarLabGameMode::TickTireTypesTest(ACarPawn* C)
{
    if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto Finish=[&](bool Passed){
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    constexpr int32 Count=int32(ECarTire::Count);
    const int32 Run=WorkflowStage/4;
    const int32 Phase=WorkflowStage%4;
    const bool Gravel=Run>=Count;
    if (Phase==0) {
        C->TireType=ECarTire(Run%Count);
        if (Gravel) C->DriveRally(); else C->DriveTrack();
        ++WorkflowStage;
        Elapsed=0;
        return;
    }
    if (Elapsed>14 || !C->bOnCircuit || C->OnRally()!=Gravel) {
        WorkflowReference->SetNumberField(TEXT("failed_stage"),WorkflowStage);
        Finish(false);
        return;
    }
    auto* M=C->Movement();
    const float Speed=M->GetForwardSpeed()*.01f;
    if (Phase==1) {
        if (Speed<13.f) {
            C->SetControls(Elapsed>.75f ? .85f : 0.f,0,0);
            return;
        }
        C->SetControls(0,1,0);
        DriveStart=C->GetActorLocation();
        BrakeStartSpeed=Speed;
        ++WorkflowStage;
        return;
    }
    const float Target=Phase==2 ? 10.f : 2.f;
    if (Speed<=Target) {
        const float Fraction=(BrakeStartSpeed-Target)/(BrakeStartSpeed-Speed);
        const FVector Position=FMath::Lerp(DriveStart,C->GetActorLocation(),Fraction);
        const FVector Grid=C->CircuitRoute()->GetLocationAtDistanceAlongSpline(0,ESplineCoordinateSpace::World);
        const double Crossing=FVector::Dist2D(Grid,Position)*.01;
        if (Phase==2) {
            for (int32 I=0; I<4; ++I) {
                const auto& W=M->GetWheelState(I);
                if (!W.bInContact || !W.PhysMaterial.IsValid() ||
                    (W.PhysMaterial->GetFName()==TEXT("PM_LooseGravel"))!=Gravel) {
                    WorkflowReference->SetNumberField(TEXT("unexpected_contact_run"),Run);
                    Finish(false);
                    return;
                }
            }
            // Save the first crossing and continue to the second.
            WorkflowReference->SetNumberField(TEXT("start_m"),Crossing);
        } else {
            const FString Key=FString(Gravel ? TEXT("gravel_") : TEXT("pavement_"))+CarTires::Name(C->TireType)+TEXT("_m");
            WorkflowReference->SetNumberField(Key,Crossing-WorkflowReference->GetNumberField(TEXT("start_m")));
            WorkflowReference->RemoveField(TEXT("start_m"));
            if (Run==2*Count-1) {
                auto D=[&](const TCHAR* Field){return WorkflowReference->GetNumberField(Field);};
                Finish(D(TEXT("pavement_Racing_m"))<D(TEXT("pavement_Street_m")) &&
                    D(TEXT("pavement_Street_m"))<D(TEXT("pavement_Dirt_m")) &&
                    D(TEXT("gravel_Dirt_m"))<D(TEXT("gravel_Street_m")) &&
                    D(TEXT("gravel_Street_m"))<D(TEXT("gravel_Racing_m")));
                return;
            }
        }
        ++WorkflowStage;
    }
    BrakeStartSpeed=Speed;
    DriveStart=C->GetActorLocation();
}
