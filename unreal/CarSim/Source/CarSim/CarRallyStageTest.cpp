#include "CarLab.h"
#include "Components/SkeletalMeshComponent.h"
#include "CornerRoad.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "CarVenues.h"
#include "UnrealClient.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Misc/CommandLine.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Dom/JsonObject.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

// Drive from the grid through the finish using only normal vehicle controls.
void ACarLabGameMode::TickRallyStageTest(ACarPawn* C)
{
    if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& Report=*WorkflowReference;
    auto Finish=[&](bool Ok) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Ok);
    };
    if (!WorkflowStage) {
        const auto& Registry=FCarVenueRegistry::Get();
        const int32 Index=Registry.Routes().IndexOfByPredicate([](const auto& R){
            return R.Source==ECarRouteSource::RallyStage;
        });
        if (Index==INDEX_NONE) { Finish(false); return; }
        C->OpenGarage();
        C->bRaceHill=!FParse::Param(FCommandLine::Get(),TEXT("StageLab"));
        Report.SetBoolField(TEXT("race_car"),C->bRaceHill);
        C->TireType=ECarTire::Dirt;
        if(FParse::Param(FCommandLine::Get(),TEXT("LooseTest"))){
            C->DirtBalance=EDirtBalance::Loose;
            C->DriverAids={ECarAssist::Low,ECarAssist::Low};
        }
        C->OpenTracks();
        if (Index==6) C->QuickAction(TEXT("QuickNext"));
        else C->QuickAction(FName(*FString::Printf(TEXT("QuickVenue%d"),Index)));
        if (C->TrackChoice!=Index) { Finish(false); return; }
        C->QuickAction(FParse::Param(FCommandLine::Get(),TEXT("StableTest"))?TEXT("QuickStable"):TEXT("QuickDrive"));
        if (!C->HillCourse || !C->OnLooseCourse() || !C->HillCourse->IsRallyStage()) { Finish(false); return; }
        Report.SetStringField(TEXT("key"),C->HillRouteKey);
        Report.SetNumberField(TEXT("length_m"),C->HillCourse->DistanceM);
        Report.SetNumberField(TEXT("notes"),C->HillCourse->PaceNotes.Num());
        int32 Trees=0;
        for (const auto& Group : C->HillCourse->Forest)
            if (Group->IsRegistered() && Group->GetStaticMesh()) Trees+=Group->GetInstanceCount();
        Report.SetNumberField(TEXT("trees"),Trees);
        if (!Trees) { Finish(false); return; }
        TArray<UProceduralMeshComponent*> Meshes;
        C->HillCourse->GetComponents(Meshes);
        int32 Props=0;
        for (auto* Mesh : Meshes)
            if (Mesh->ComponentTags.Num() && Mesh->ComponentTags[0].ToString().StartsWith(TEXT("rallykit."))) ++Props;
        Report.SetNumberField(TEXT("rallykit_models"),Props);
        if(FParse::Param(FCommandLine::Get(),TEXT("MortonRun"))){
            if(!C->HillRouteKey.Contains(TEXT("morton-cutoff"))){Finish(false);return;}
            C->Hill.Started=true;
            double LaunchM=1016.;
            FParse::Value(FCommandLine::Get(),TEXT("LaunchM="),LaunchM);
            C->Hill.RejoinM=FMath::Clamp(LaunchM,900.,1150.);
            C->RecoverHillClimb();
        }
        WorkflowStage=1;
        Elapsed=0;
        return;
    }
    if (!C->HillCourse) { Finish(false); return; }
    const auto& Course=*C->HillCourse;
    #include "PondSurvey.inl"
    #include "ForestSurvey.inl"
    #include "CornerTrace.inl"
    const auto& Run=C->Hill;
    const double Station=Run.DistanceM;
    const auto Local=Course.GetActorTransform().InverseTransformPosition(C->GetActorLocation());
    if (Run.Started) AITestMaxError=FMath::Max(AITestMaxError,float(FVector::Dist2D(Course.At(Station),Local)*.01));
    int32 Contacts=0;
    for (int32 I=0; I<4; ++I) {
        const auto& Wheel=C->Movement()->GetWheelState(I);
        if (Wheel.bInContact && Wheel.PhysMaterial.IsValid() &&
            Wheel.PhysMaterial->GetFName()==TEXT("PM_LooseGravel")) ++Contacts;
    }
    if (Contacts==4) GravelTime+=GetWorld()->GetDeltaSeconds();
    #include "MortonRun.inl"
    if (Run.Finished || Elapsed>Course.DistanceM/4.+10 || AITestMaxError>6 || (Elapsed>12 && !Run.Started)) {
        Report.SetNumberField(TEXT("distance_m"),Station);
        Report.SetNumberField(TEXT("time_s"),Run.Time);
        Report.SetNumberField(TEXT("splits"),Run.Splits.Num());
        for (int32 I=0; I<Run.Splits.Num(); ++I)
            Report.SetNumberField(FString::Printf(TEXT("split_%d_s"),I+1),Run.Splits[I]);
        Report.SetNumberField(TEXT("four_wheels_gravel_s"),GravelTime);
        Report.SetNumberField(TEXT("max_error_m"),AITestMaxError);
        const bool Ok=Run.Finished && Run.NewBest && Run.Recoveries==0 &&
            Run.Splits.Num()==Course.SplitStations.Num() && GravelTime>Run.Time*.85 && AITestMaxError<2.5;
        TWeakObjectPtr<ACarHillCourse> Old=C->HillCourse;
        C->OpenGarage();
        Finish(Ok && !Old.IsValid() && !C->OnLooseCourse());
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("StagePreview"))) {
        if (!bPreviewRequested && Elapsed>1.5f) {
            FScreenshotRequest::RequestScreenshot(TEXT("stage-grid.png"),false,false);
            bPreviewRequested=true;
        }
        if (WorkflowStage==1 && Station>45.) {
            FScreenshotRequest::RequestScreenshot(TEXT("stage-road.png"),false,false);
            WorkflowStage=2;
        }
        if (Station>52.) { Finish(WorkflowStage==2 && Run.Started); return; }
        if (Elapsed<2.) return;
    }
    if (Elapsed<1.f) return;
    double Pulse=-1000.;
    FParse::Value(FCommandLine::Get(),TEXT("BendPulse="),Pulse);
    if(Pulse>0. && Station>Pulse+52.){Finish(true);return;}
    const double Look=Station+8.;
    FVector Target=Course.At(Look);
    if (Look>Course.DistanceM) Target+=(Look-Course.DistanceM)*100.*(Course.Road.Last()-Course.Road.Last(1)).GetSafeNormal();
    const FVector Aim=C->GetActorTransform().InverseTransformPosition(Course.GetActorTransform().TransformPosition(Target))*.01;
    const float Speed=C->Movement()->GetForwardSpeed()*.01f;
    const float Scale=C->Movement()->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(Speed*2.23694f);
    const float Angle=FMath::RadiansToDegrees(FMath::Atan2(5.35*Aim.Y,FMath::Max(1.,Aim.SizeSquared2D())));
    const float Input=FMath::Clamp(Angle/FMath::Max(1.f,C->MaxSteeringDeg*Scale),-1.f,1.f);
    if(Pulse>0. && Station>=Pulse && Station<Pulse+4.){
        C->SetControls(.78f,0.f,.48f);
        return;
    }
    C->SetControls(FMath::Clamp((10.f-Speed)*.3f,0.f,.65f),FMath::Clamp((Speed-10.3f)*.4f,0.f,.6f),
        FMath::Sign(Input)*FMath::Sqrt(FMath::Abs(Input)));
}
