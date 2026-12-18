#include "CarLab.h"
#include "CarMovement.h"
#include "CarHUDCache.h"
#include "CarPerformanceLab.h"
#include "Misc/ScopeExit.h"
#include "SurfaceLab.h"
#include "CarVenueTests.h"
#include "CarHillFilm.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif
#include "CarDrivingAudio.h"
#include "AudioDevice.h"
#include "CarTrace.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include <limits>
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CoreDelegates.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PBDRigidsSolver.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"

ACarLabGameMode::ACarLabGameMode(){DefaultPawnClass=ACarPawn::StaticClass();HUDClass=ACarLabHUD::StaticClass();PrimaryActorTick.bCanEverTick=true;}
void ACarLabGameMode::BeginPlay()
{
    Super::BeginPlay();
    FParse::Value(FCommandLine::Get(),TEXT("CarTest="),TestName);
    SettledLoads.Init(0,4);
    TimingInitialDelta=FApp::GetFixedDeltaTime();
    bTimingInitialFixed=FApp::UseFixedTimeStep();
    TimingInitialPhysicsDelta=GetWorld()->GetPhysicsScene()->GetSolver()->GetAsyncDeltaTime();
    FParse::Value(FCommandLine::Get(),TEXT("CarWallFPS="),TimingWallFPS);
    if(!TestName.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("CarPerformance")))
        Performance=MakeShared<FCarPerformanceLab>();
}
void ACarLabGameMode::Tick(float D){
    Super::Tick(D);if(TestName.IsEmpty()||bWroteReport)return;
    auto* PC=GetWorld()->GetFirstPlayerController();auto* C=PC?Cast<ACarPawn>(PC->GetPawn()):nullptr;
    if(!C||C->Movement()->Wheels.Num()!=4)return;
    C->bTestMode=true;Elapsed+=D;
    ON_SCOPE_EXIT { if(Performance && bWroteReport)Performance->Save(); };
    if(Performance && TickPerformance(C))return;
    if(TestName==TEXT("surfaces") || TestName==TEXT("surfacepower") || TestName==TEXT("surfaceturn") || TestName==TEXT("surfacecross")){
        #include "SurfaceTest.inl"
        return;
    }
    if(TestName==TEXT("hud_cache")){
        bWroteReport=true;
        auto Report=MakeShared<FJsonObject>();
        const bool Passed=TestCarHUDCache(*Report);
        WriteLabTest(TestName,Report,Passed);
        return;
    }
    if(TestName==TEXT("telemetry_review")){
        if(Elapsed<2.)return;
        if(!WorkflowStage){
            WorkflowStage=1;
            C->ReviewTelemetry();
            C->CloseQuickMenu(); // Resume while the worker writes the flushed snapshot.
            return;
        }
        if(C->bReportPending && Elapsed<30.)return;
        auto Report=MakeShared<FJsonObject>();
        const FString Path=FPaths::ChangeExtension(C->TelemetryPath,TEXT("html"));
        Report->SetStringField(TEXT("message"),C->LogMessage);
        FCarPowerReading Probe;
        Probe.Publish(-1.f,.25f);
        const FVector2f Low=Probe.Read();
        Probe.Publish(8.f,std::numeric_limits<float>::quiet_NaN());
        const FVector2f High=Probe.Read();
        const bool Bounded=Low.Equals(FVector2f(0.f,.25f)) && High.Equals(FVector2f(1.f,0.f));
        Report->SetBoolField(TEXT("bounded_power"),Bounded);
        bWroteReport=true;
        WriteLabTest(TestName,Report,Bounded && C->LogMessage==TEXT("Report saved") && FPaths::FileExists(Path));
        return;
    }
    if(TestName==TEXT("note_sweep")){
        bWroteReport=true;
        auto Report=MakeShared<FJsonObject>();
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");
        const bool Rendered=FPaths::FileExists(Dir/TEXT("sound.bin")) && FCarHillFilm::Sound(Dir);
        WriteLabTest(TestName,Report,Rendered);
        return;
    }
    if(TestName==TEXT("car_selection")){
        #include "RoadCarsTest.inl"
        return;
    }
    if(TestName.StartsWith(TEXT("suite_"))){TickDrivingSuite(C,D);return;}
#if PLATFORM_WINDOWS
    if (TestName==TEXT("wheel_input")) {
        if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
        if (C->WinWheel->Test(*C,Elapsed,*WorkflowReference)) {
            bWroteReport=true;
            WriteLabTest(TestName,WorkflowReference.ToSharedRef(),!WorkflowReference->HasField(TEXT("error")));
        }
        return;
    }
#endif
    if(TestName.StartsWith(TEXT("hill_spool_")) || TestName.StartsWith(TEXT("hill_ride")) || TestName==TEXT("hill_calibration") || TestName==TEXT("hill_launch") || TestName==TEXT("hill_pace") || TestName==TEXT("hill_line")){TickHillCalibrationTest(C);return;}
    if(TestName==TEXT("venues")){
        auto Report=MakeShared<FJsonObject>();
        const bool Passed=TestCarVenues(*C,*Report);
        bWroteReport=true;
        WriteLabTest(TestName,Report,Passed);
        return;
    }
    if(TestName==TEXT("rally_stage")){TickRallyStageTest(C);return;}
    if(TestName==TEXT("hill_climb")){TickHillClimbTest(C);return;}
    if(TestName==TEXT("hill_brake") || TestName==TEXT("hill_brake_half")){TickHillBrakeTest(C);return;}
    if(TestName==TEXT("driver_aids")){TickDriverAidsTest(C);return;}
    if(TestName==TEXT("tire_types")){TickTireTypesTest(C);return;}
    if(TestName==TEXT("circuit_handling")){TickCircuitHandlingTest(C);return;}
    if(TestName==TEXT("rally")){TickRallyTest(C,D);return;}
    if(TestName==TEXT("rally_ground")){TickRallyGroundTest(C);return;}
    if(TestName==TEXT("seasons")){TickSeasonTest(C);return;}
    if(TestName==TEXT("dirt_pad") || TestName==TEXT("pad_features")){TickDirtPadTest(C);return;}
    if(TestName==TEXT("rally_brake") || TestName==TEXT("rally_balance") || TestName==TEXT("rear_lock") ||
       TestName==TEXT("brake_turn") || TestName==TEXT("snow_handbrake")){TickRallyBrakeTest(C);return;}
    if(TestName==TEXT("hill_response")){TickHillResponseTest(C);return;}
    if(TestName.StartsWith(TEXT("hill_turnaround_"))){TickHillTurnaroundTest(C);return;}
    if(TestName.StartsWith(TEXT("power_turn_"))){TickPowerTurnTest(C);return;}
    if(TestName==TEXT("hill_sound")){TickHillSoundTest(C);return;}
    if(TestName==TEXT("hill_gravel_audio")){TickHillGravelAudioTest(C);return;}
    if(TestName==TEXT("hill_handling") || TestName==TEXT("hill_handling_left")){TickHillHandlingTest(C);return;}
    if(TestName==TEXT("hill_corner") || TestName==TEXT("hill_corner_left")){TickHillCornerTest(C);return;}
    if(TestName==TEXT("hill_power") || TestName==TEXT("hill_power_left") || TestName==TEXT("hill_exit") || TestName==TEXT("hill_exit_left")){TickHillPowerTest(C);return;}
    if(TestName==TEXT("hill_shoulders")){TickHillShoulderTest(C);return;}
    if(TestName==TEXT("hill_obstacles")){TickHillObstacleTest(C);return;}
    if(TestName==TEXT("hill_parking")){TickHillParkingTest(C);return;}
    if(TestName==TEXT("reverse_drive")){TickReverseDriveTest(C);return;}
    if(TestName==TEXT("hill_reverse")){TickHillReverseTest(C);return;}
    if(TestName==TEXT("audio")){TickAudioTest(C);return;}
    if(TestName==TEXT("tire_effects")){TickTireEffectsTest(C);return;}
    if(TestName==TEXT("grip_front")||TestName==TEXT("grip_rear")||TestName==TEXT("grip_brake")||TestName==TEXT("grip_loose")){TickGripAudioTest(C);return;}
    if(TestName==TEXT("ghost_lap") || TestName==TEXT("ghost_reload")){TickGhostTest(C);return;}
    if(TestName==TEXT("preview")){TickPreview(C);return;}
    if(TestName==TEXT("skid_comparison") || TestName==TEXT("wheel_replay")){TickSetupStudyTest(C);return;}
    if(TestName==TEXT("spring_comparison")){TickSpringComparisonTest(C);return;}
    if(TestName==TEXT("walkthrough")){TickTourTest(C);return;}
    if(TestName==TEXT("menu")){TickMenuTest(C);return;}
    if(TestName==TEXT("controller")){if(Elapsed>.25f)FinishControllerTest(C);return;}
    if(TestName==TEXT("workflow")||TestName==TEXT("skid_trace")){TickWorkflowTest(C);return;}
    if(TestName==TEXT("step_bump")||TestName==TEXT("step_smooth")||TestName==TEXT("spatial_smooth")||TestName==TEXT("phase_smooth")){TickStepStudy(C,D);return;}
    if(TestName.StartsWith(TEXT("timing_"))){
        // Test-only wall pacing. Fixed engine timing bypasses t.MaxFPS. This
        // deliberately varies wall time per frame without changing sim time.
        const double Now=FPlatformTime::Seconds();
        if(TimingWallFPS>0&&TimingLastWall>0)FPlatformProcess::SleepNoStats(FMath::Max(0.,1./TimingWallFPS-(Now-TimingLastWall)));
        const double Paced=FPlatformTime::Seconds();
        if(TimingLastWall>0){TimingWallDtSum+=Paced-TimingLastWall;++TimingWallTicks;}
        TimingLastWall=Paced;TickTimingTest(C,D);return;
    }
    auto* M=C->Movement();float V=FMath::Abs(M->GetForwardSpeed())/100;MaxSpeed=FMath::Max(MaxSpeed,V);
    if(TestName==TEXT("garage")){FinishGarageTest(C);return;}
    if(TestName==TEXT("skidpad_surface")){
        bWroteReport=true;FString Text,Reason;TSharedPtr<FJsonObject> Config;
        FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/skidpad.json")));FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Config);
        auto Report=MakeShared<FJsonObject>();if(!Config.IsValid()){WriteLabTest(TestName,Report,false);return;}
        const bool Clear=C->VerifySkidpadSurface(Config,Reason);
        auto* Obstacle=GetWorld()->SpawnActor<AStaticMeshActor>();auto* Component=Obstacle->GetStaticMeshComponent();Component->SetMobility(EComponentMobility::Movable);Component->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Obstacle->SetActorLocation(FVector((Config->GetNumberField(TEXT("center_x_m"))+Config->GetNumberField(TEXT("radius_m")))*100,Config->GetNumberField(TEXT("center_y_m"))*100,10));Obstacle->SetActorScale3D(FVector(.2));Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        const bool ObstacleRejected=!C->VerifySkidpadSurface(Config,Reason);Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const bool Restored=C->VerifySkidpadSurface(Config,Reason);Obstacle->Destroy();C->StartSkidpadProtocol(0);const bool InvalidSign=!C->bBenchRunning;
        Report->SetBoolField(TEXT("flat_corridor_verified"),Clear);Report->SetBoolField(TEXT("obstacle_in_corridor_rejected"),ObstacleRejected);Report->SetBoolField(TEXT("clear_corridor_restored"),Restored);Report->SetBoolField(TEXT("invalid_turn_sign_rejected"),InvalidSign);
        WriteLabTest(TestName,Report,Clear&&ObstacleRejected&&Restored&&InvalidSign);return;
    }
    if(TestName.StartsWith(TEXT("skidpad"))){
        const bool RaceCircle=TestName==TEXT("skidpad_race");
        if(!bBenchTestStarted){
            C->bRacePadTest=RaceCircle;
            if(TestName==TEXT("skidpad_unsupported")){C->VehicleMassKg=2500;C->FrontWeightFraction=.7f;C->FrontSpringRate=C->RearSpringRate=10000;}
            FString Direction;FParse::Value(FCommandLine::Get(),TEXT("CarSkidDirection="),Direction);
            if(!Direction.IsEmpty()&&Direction!=TEXT("right")&&Direction!=TEXT("left")){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("CarSkidDirection must be exactly right or left."));bWroteReport=true;WriteLabTest(TestName,Error,false);return;}
            C->StartSkidpadProtocol(Direction==TEXT("left")||TestName==TEXT("skidpad_left")?-1:1);bBenchTestStarted=true;
            if(!C->bBenchRunning){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),C->GarageMessage);bWroteReport=true;WriteLabTest(TestName,Error,false);}return;
        }
        if(TestName==TEXT("skidpad_cancel")&&Elapsed>2&&C->bBenchRunning){C->OpenGarage();return;}
        if(C->bBenchRunning)return;bWroteReport=true;
        const TCHAR* Protocol=RaceCircle ? TEXT("race_circle_v1") : TEXT("skidpad_v1");
        if(!C->LastBenchResult.IsValid()||C->LastBenchResult->GetStringField(TEXT("protocol"))!=Protocol){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),C->GarageMessage);WriteLabTest(TestName,Error,false);return;}
        const auto Run=C->LastBenchResult;auto Checks=MakeShared<FJsonObject>();bool Pass=Run->GetBoolField(TEXT("completed"));
        if(RaceCircle) {
            Pass &= C->UsesRaceCar() && Run->GetObjectField(TEXT("execution_timing"))->GetBoolField(TEXT("physics_mode_restored"));
        }
        else if(TestName==TEXT("skidpad_cancel"))Pass=!Pass&&C->bSetupOpen;
        else if(TestName==TEXT("skidpad_unsupported"))Pass=!Pass&&!Run->GetObjectField(TEXT("metrics"))->GetBoolField(TEXT("static_support_valid"));
        else if(Pass){
            FString Reason,Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Run.ToSharedRef(),Writer);
            auto Clone=[&](){TSharedPtr<FJsonObject> Other;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);return Other;};
            Checks->SetBoolField(TEXT("valid_controlled_runs_comparable"),C->AreBenchResultsComparable(Run,Run,Reason));
            auto Other=Clone();Other->GetObjectField(TEXT("conditions"))->SetNumberField(TEXT("turn_sign"),-Run->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign")));
            Checks->SetBoolField(TEXT("opposite_turn_comparison_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->SetStringField(TEXT("protocol"),TEXT("smooth_bump_lane_v1"));Checks->SetBoolField(TEXT("cross_protocol_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("metrics"))->SetBoolField(TEXT("tracking_valid"),false);Checks->SetBoolField(TEXT("invalid_driver_tracking_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("metrics"))->SetBoolField(TEXT("steady_state_valid"),false);Checks->SetBoolField(TEXT("unsteady_run_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("sample_count"),10);Checks->SetBoolField(TEXT("invalid_sampling_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("conditions"))->SetStringField(TEXT("clock_policy"),TEXT("external_clock_v1"));Checks->SetBoolField(TEXT("uncontrolled_clock_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("physics_mode_restored"),false);Checks->SetBoolField(TEXT("unrestored_physics_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("conditions"))->SetStringField(TEXT("driver"),TEXT("pure_pursuit_2.675m_lookahead_3plus0.25v_3to6m_interp5_6s_speed_ramp_PI_0.35_0.08_ff0.035_v2"));Checks->SetBoolField(TEXT("previous_driver_revision_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            Other=Clone();Other->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("driver_parameters"))->SetNumberField(TEXT("radius_correction_integral_gain_per_s"),.5);Checks->SetBoolField(TEXT("changed_driver_parameters_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
            for(const auto& Pair:Checks->Values)Pass&=Pair.Value->AsBool();
        }
        Run->SetObjectField(TEXT("acceptance_checks"),Checks);Run->SetStringField(TEXT("experiment_report"),C->BenchReportPath);WriteLabTest(TestName,Run.ToSharedRef(),Pass);return;
    }
    if(TestName==TEXT("trace")){
        if(!bBenchTestStarted){C->StartBumpTest();bBenchTestStarted=true;return;}
        if(!C->bBenchRunning){bWroteReport=true;FinishTraceTest(C);}return;
    }
    if(TestName==TEXT("spatial_geometry")){
        bWroteReport=true;auto Report=MakeShared<FJsonObject>();
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/VehicleLab/Track/Spatial/Segments32/SM_SmoothBump_0.SM_SmoothBump_0"));
        if(!Mesh||!Mesh->GetBodySetup()||Mesh->GetBodySetup()->AggGeom.ConvexElems.IsEmpty()||Mesh->GetBodySetup()->AggGeom.ConvexElems[0].VertexData.IsEmpty()){Report->SetStringField(TEXT("error"),TEXT("Spatial test mesh is missing"));WriteLabTest(TestName,Report,false);return;}
        auto& Vertex=Mesh->GetBodySetup()->AggGeom.ConvexElems[0].VertexData[0];const FVector Original=Vertex;Vertex.Z+=2;
        const bool Configured=C->ConfigureSmoothSpatialStudy(32);C->StartSmoothBumpTest();const bool Rejected=!C->bBenchRunning;Vertex=Original;
        FString Text,Reason;TSharedPtr<FJsonObject> Base;FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/smooth_bump_lane.json")));FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Base);
        UStaticMeshComponent* Production=nullptr;for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(TEXT("VehicleLabSmoothBump_0"))){Production=It->GetStaticMeshComponent();break;}
        bool ChannelRejected=false;if(Production){const auto Response=Production->GetCollisionResponseToChannel(ECC_WorldDynamic);Production->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Ignore);C->StartSmoothBumpTest();ChannelRejected=!C->bBenchRunning;Production->SetCollisionResponseToChannel(ECC_WorldDynamic,Response);if(C->bBenchRunning)C->CancelBench();}
        const bool Restored=C->IsSmoothSpatialStudyRestored()&&Base.IsValid()&&C->VerifySmoothBumpGeometry(Base,Reason);
        Report->SetBoolField(TEXT("configured"),Configured);Report->SetBoolField(TEXT("malformed_variant_rejected"),Rejected);Report->SetBoolField(TEXT("actual_wheel_trace_channel_ignore_rejected"),ChannelRejected);Report->SetBoolField(TEXT("production_geometry_restored_and_verified"),Restored);Report->SetBoolField(TEXT("clock_never_activated"),!C->IsExperimentClockActive());
        WriteLabTest(TestName,Report,Configured&&Rejected&&ChannelRejected&&Restored&&!C->IsExperimentClockActive());return;
    }
    if(TestName==TEXT("bump_smooth_geometry")){
        bWroteReport=true;UStaticMeshComponent* Obstacle=nullptr;
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(TEXT("VehicleLabSmoothBump_0"))){Obstacle=It->GetStaticMeshComponent();break;}
        auto Report=MakeShared<FJsonObject>();if(!Obstacle){Report->SetStringField(TEXT("error"),TEXT("Smooth geometry not found"));WriteLabTest(TestName,Report,false);return;}
        auto* Body=Obstacle->GetStaticMesh()->GetBodySetup();
        if(!Body||Body->AggGeom.ConvexElems.IsEmpty()||Body->AggGeom.ConvexElems[0].VertexData.IsEmpty()){WriteLabTest(TestName,Report,false);return;}
        const FVector Position=Obstacle->GetComponentLocation();const auto Mobility=Obstacle->Mobility;const auto Collision=Obstacle->GetCollisionEnabled();
        Obstacle->SetMobility(EComponentMobility::Movable);Obstacle->SetWorldLocation(Position+FVector(1,0,0));
        C->StartSmoothBumpTest();const bool MovedRejected=!C->bBenchRunning;
        Obstacle->SetWorldLocation(Position);Obstacle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->StartSmoothBumpTest();const bool CollisionRejected=!C->bBenchRunning;Obstacle->SetCollisionEnabled(Collision);
        auto& Vertex=Body->AggGeom.ConvexElems[0].VertexData[0];const FVector Original=Vertex;Vertex.Z+=1;
        C->StartSmoothBumpTest();const bool VertexRejected=!C->bBenchRunning;Vertex=Original;
        Obstacle->SetMobility(Mobility);C->StartSmoothBumpTest();const bool Restored=C->bBenchRunning;C->CancelBench();
        Report->SetBoolField(TEXT("moved_collision_geometry_rejected"),MovedRejected);Report->SetBoolField(TEXT("disabled_collision_rejected"),CollisionRejected);
        Report->SetBoolField(TEXT("modified_convex_vertex_rejected"),VertexRejected);Report->SetBoolField(TEXT("restored_geometry_starts"),Restored);
        WriteLabTest(TestName,Report,MovedRejected&&CollisionRejected&&VertexRejected&&Restored);return;
    }
    if(TestName==TEXT("bump_geometry")){
        bWroteReport=true;UStaticMeshComponent* Obstacle=nullptr;
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(TEXT("VehicleLabBump_0"))){Obstacle=It->GetStaticMeshComponent();break;}
        auto Report=MakeShared<FJsonObject>();if(!Obstacle){Report->SetStringField(TEXT("error"),TEXT("Bump geometry not found"));WriteLabTest(TestName,Report,false);return;}
        const FVector Position=Obstacle->GetComponentLocation();const auto Mobility=Obstacle->Mobility;const auto Collision=Obstacle->GetCollisionEnabled();
        Obstacle->SetMobility(EComponentMobility::Movable);Obstacle->SetWorldLocation(Position+FVector(1,0,0));
        C->StartBumpTest();const bool MovedRejected=!C->bBenchRunning;
        Obstacle->SetWorldLocation(Position);Obstacle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->StartBumpTest();const bool CollisionRejected=!C->bBenchRunning;
        Obstacle->SetCollisionEnabled(Collision);
        const auto WheelResponse=Obstacle->GetCollisionResponseToChannel(ECC_WorldDynamic);
        Obstacle->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Ignore);
        C->StartBumpTest();const bool IgnoredWheelTraceRejected=!C->bBenchRunning;
        C->CancelBench();
        Obstacle->SetCollisionResponseToChannel(ECC_WorldDynamic,WheelResponse);
        const auto ObjectType=Obstacle->GetCollisionObjectType();
        Obstacle->SetCollisionObjectType(ECC_Vehicle); // The suspension query ignores vehicle objects.
        C->StartBumpTest();const bool IgnoredObjectRejected=!C->bBenchRunning;
        C->CancelBench();
        Obstacle->SetCollisionObjectType(ObjectType);
        Obstacle->SetMobility(Mobility);C->StartBumpTest();const bool Restored=C->bBenchRunning;C->CancelBench();
        Report->SetBoolField(TEXT("moved_collision_geometry_rejected"),MovedRejected);Report->SetBoolField(TEXT("disabled_collision_rejected"),CollisionRejected);Report->SetBoolField(TEXT("restored_geometry_starts"),Restored);
        Report->SetBoolField(TEXT("ignored_wheel_trace_rejected"),IgnoredWheelTraceRejected);
        Report->SetBoolField(TEXT("ignored_object_type_rejected"),IgnoredObjectRejected);
        WriteLabTest(TestName,Report,MovedRejected&&CollisionRejected&&IgnoredWheelTraceRejected&&IgnoredObjectRejected&&Restored);return;
    }
    if(TestName.StartsWith(TEXT("bump"))){
        if(!bBenchTestStarted){
            if(TestName==TEXT("bump_unsupported")){C->VehicleMassKg=2500;C->FrontWeightFraction=.7f;C->FrontSpringRate=C->RearSpringRate=10000;}
            if(TestName==TEXT("bump_smooth_spatial_cancel"))C->ConfigureSmoothSpatialStudy(128);
            if(TestName==TEXT("bump_smooth_phase_cancel")){C->ConfigureExperimentStepStudy(120);C->ConfigureSmoothSpatialStudy(64);C->ConfigureSmoothEntryPhase(3);}
            if(TestName.StartsWith(TEXT("bump_smooth")))C->StartSmoothBumpTest();else C->StartBumpTest();bBenchTestStarted=true;return;
        }
        if((TestName==TEXT("bump_cancel")||TestName==TEXT("bump_smooth_cancel")||TestName==TEXT("bump_smooth_spatial_cancel")||TestName==TEXT("bump_smooth_phase_cancel"))&&Elapsed>2&&C->bBenchRunning){C->OpenGarage();return;}
        if(!C->bBenchRunning){
            bWroteReport=true;
            if(!C->LastBenchResult.IsValid()||C->LastBenchResult->GetStringField(TEXT("protocol"))!=(TestName.StartsWith(TEXT("bump_smooth"))?TEXT("smooth_bump_lane_v1"):TEXT("bump_lane_v1"))){
                auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),C->GarageMessage);WriteLabTest(TestName,Error,false);return;
            }
            bool Pass=(TestName==TEXT("bump_cancel")||TestName==TEXT("bump_smooth_cancel")||TestName==TEXT("bump_smooth_spatial_cancel")||TestName==TEXT("bump_smooth_phase_cancel"))?!C->LastBenchResult->GetBoolField(TEXT("completed"))&&C->bSetupOpen:C->LastBenchResult->GetBoolField(TEXT("completed"));
            if(TestName==TEXT("bump_smooth_spatial_cancel")||TestName==TEXT("bump_smooth_phase_cancel")){
                const auto Timing=C->LastBenchResult->GetObjectField(TEXT("execution_timing"));FString Text,Reason;TSharedPtr<FJsonObject> Base;
                FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/smooth_bump_lane.json")));FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Base);
                if(TestName==TEXT("bump_smooth_phase_cancel"))Pass&=C->LastBenchResult->GetObjectField(TEXT("conditions"))->GetBoolField(TEXT("road_entry_phase_study"))&&C->LastBenchResult->GetObjectField(TEXT("spatial_execution"))->GetBoolField(TEXT("production_locations_restored"));
                Pass&=C->IsSmoothSpatialStudyRestored()&&Base.IsValid()&&C->VerifySmoothBumpGeometry(Base,Reason)&&Timing->GetBoolField(TEXT("clock_restored"))&&Timing->GetBoolField(TEXT("physics_mode_restored"));
            }
            if(TestName==TEXT("bump_unsupported"))Pass=!C->LastBenchResult->GetBoolField(TEXT("completed"))&&!C->LastBenchResult->GetObjectField(TEXT("metrics"))->GetBoolField(TEXT("static_support_valid"));
            if((TestName==TEXT("bump")||TestName==TEXT("bump_smooth"))&&Pass){
                FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(C->LastBenchResult.ToSharedRef(),Writer);
                TSharedPtr<FJsonObject> Other;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);
                Other->SetStringField(TEXT("protocol"),TEXT("straight_bench_v1"));
                auto Metrics=Other->GetObjectField(TEXT("metrics"));Metrics->SetBoolField(TEXT("target_speed_reached"),true);Metrics->SetBoolField(TEXT("stopped"),true);
                Metrics->SetNumberField(TEXT("zero_to_40_kmh_s"),2);Metrics->SetNumberField(TEXT("braking_distance_m"),10);Metrics->SetNumberField(TEXT("brake_entry_speed_kmh"),40);Metrics->SetNumberField(TEXT("bounce_recovery_s"),.7);
                FString Reason;const bool CrossRejected=C->IsBenchResultValid(C->LastBenchResult)&&!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);Other->GetObjectField(TEXT("metrics"))->SetBoolField(TEXT("sampling_valid"),false);
                const bool SamplingRejected=!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);
                auto Values=Other->GetObjectField(TEXT("metrics"));Values->SetNumberField(TEXT("sample_count"),Values->GetNumberField(TEXT("sample_count"))/2);
                const bool CadenceRejected=!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                const bool ActualComparable=C->AreBenchResultsComparable(C->LastBenchResult,C->LastBenchResult,Reason);
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);
                Other->SetStringField(TEXT("protocol"),TestName==TEXT("bump_smooth")?TEXT("bump_lane_v1"):TEXT("smooth_bump_lane_v1"));
                const bool RoadProtocolRejected=!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);Other->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("physics_mode_restored"),false);
                const bool RestoreRejected=!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);Other->GetObjectField(TEXT("execution_timing"))->SetNumberField(TEXT("tick_max_s"),1./60.);
                const bool TickRejected=!C->AreBenchResultsComparable(C->LastBenchResult,Other,Reason);
                TSharedPtr<FJsonObject> Legacy;
                FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Legacy);FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Other);
                for(const auto& Run:{Legacy,Other}){const auto Conditions=Run->GetObjectField(TEXT("conditions"));Conditions->SetBoolField(TEXT("fixed_game_tick"),false);Conditions->RemoveField(TEXT("clock_policy"));Conditions->RemoveField(TEXT("physics_step_mode"));Conditions->RemoveField(TEXT("physics_step_s"));}
                const bool LegacyRejected=!C->AreBenchResultsComparable(Legacy,Other,Reason);
                C->LastBenchResult->SetBoolField(TEXT("cross_protocol_comparison_rejected"),CrossRejected);
                C->LastBenchResult->SetBoolField(TEXT("invalid_sampling_comparison_rejected"),SamplingRejected);
                C->LastBenchResult->SetBoolField(TEXT("sampling_cadence_comparison_rejected"),CadenceRejected);
                C->LastBenchResult->SetBoolField(TEXT("verified_controlled_timing_comparable"),ActualComparable);
                C->LastBenchResult->SetBoolField(TEXT("different_road_protocol_rejected"),RoadProtocolRejected);
                C->LastBenchResult->SetBoolField(TEXT("unrestored_physics_comparison_rejected"),RestoreRejected);
                C->LastBenchResult->SetBoolField(TEXT("nonfixed_control_tick_comparison_rejected"),TickRejected);
                C->LastBenchResult->SetBoolField(TEXT("legacy_variable_bump_deltas_rejected"),LegacyRejected);
                Pass&=CrossRejected&&SamplingRejected&&CadenceRejected&&ActualComparable&&RoadProtocolRejected&&RestoreRejected&&TickRejected&&LegacyRejected;
            }
            WriteLabTest(TestName,C->LastBenchResult.ToSharedRef(),Pass);
        }
        return;
    }
    if(TestName.StartsWith(TEXT("history_"))){FinishHistoryTest(C);return;}
    if(TestName==TEXT("bench_cancel")){
        if(!bBenchTestStarted){C->StartBench();bBenchTestStarted=true;return;}
        if(Elapsed>=2){
            C->bTestMode=false;
            C->ThrottleInput(1);C->BrakeInput(1);C->SteeringInput(1);C->ReverseToggle();C->HandbrakeOn();
            const bool InputsBlocked=C->Throttle==0&&C->Brake==0&&C->Steering==0&&!C->bReverse;
            C->bTestMode=true;C->OpenGarage();
            const bool Cancelled=!C->bBenchRunning&&C->bSetupOpen&&C->LastBenchResult.IsValid()&&!C->LastBenchResult->GetBoolField(TEXT("completed"));
            bWroteReport=true;auto Result=MakeShared<FJsonObject>();
            Result->SetBoolField(TEXT("human_inputs_blocked_during_test"),InputsBlocked);
            Result->SetBoolField(TEXT("cancelled_to_garage_without_success"),Cancelled);
            WriteLabTest(TestName,Result,InputsBlocked&&Cancelled);
        }
        return;
    }
    if(TestName==TEXT("bench")){
        if(!bBenchTestStarted){C->StartBench();bBenchTestStarted=true;return;}
        if(!C->bBenchRunning&&C->LastBenchResult.IsValid()){
            bWroteReport=true;
            const auto Metrics=C->LastBenchResult->GetObjectField(TEXT("metrics"));
            const bool Passed=IFileManager::Get().FileExists(*C->BenchReportPath)&&C->LastBenchResult->GetBoolField(TEXT("completed"))&&Metrics->GetBoolField(TEXT("target_speed_reached"))&&Metrics->GetBoolField(TEXT("stopped"))&&FMath::Abs(Metrics->GetNumberField(TEXT("static_total_load_n"))/(C->VehicleMassKg*9.80665)-1)<.07;
            C->LastBenchResult->SetStringField(TEXT("experiment_report"),C->BenchReportPath);
            WriteLabTest(TestName,C->LastBenchResult.ToSharedRef(),Passed);
        }
        return;
    }
    if(TestName.StartsWith(TEXT("ai_"))){
        const bool Limit = TestName.StartsWith(TEXT("ai_limit"));
        if(!bAITestStarted){
            if(TestName==TEXT("ai_limit_low_grip")) C->TireGrip=.6f;
            C->SelectCircuitDriver(Limit ? ECarCircuitDriver::Limit : ECarCircuitDriver::Test);
            bAITestStarted=true;
        }
        AITestMaxError=FMath::Max(AITestMaxError,C->CrossTrackErrorM);
        if(Limit){
            const float YawRate=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInRadians().Z);
            if(V>5 && YawRate>.10f){
                AICornerTime+=D;
                AICornerSpeedSum+=D*V;
                AIMaxCornerG=FMath::Max(AIMaxCornerG,V*YawRate/9.81f);
                const float Slip=FMath::Max(C->LimitDriver.FrontSlipDeg,C->LimitDriver.RearSlipDeg);
                AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,Slip);
                if(Slip>1.f) AIGripTime+=D;
            }
            if(C->LimitDriver.IsBackingOff()) AIBackoffTime+=D;
            if(C->Brake>.12f && V>5.f) AIBrakingTime+=D;
            if(C->CompletedLaps==1 && AIFirstLap==0) AIFirstLap=C->LastLapTime;
        }
        if(C->CompletedLaps>=(Limit?2:1)||Elapsed>180)FinishAITest(C);
        return;
    }
    if(Elapsed<4){C->SetControls(0,0,0);for(int i=0;i<4;++i)SettledLoads[i]=M->GetWheelState(i).SpringForce/100;DriveStart=C->GetActorLocation();}
    else if(Elapsed<7){
        if(!bBounced){C->Bounce();bBounced=true;}
        BounceMin=FMath::Min(BounceMin,float(C->GetActorLocation().Z));BounceMax=FMath::Max(BounceMax,float(C->GetActorLocation().Z));
    }
    else if(Elapsed<12){C->SetControls(.55f,0,0);BrakeStartSpeed=V;}
    else if(Elapsed<16){C->SetControls(0,1,0);BrakeEndSpeed=V;StartYaw=C->GetActorRotation().Yaw;}
    else if(Elapsed<21){C->SetControls(.4f,0,.35f);TurnYaw=FMath::Abs(FMath::FindDeltaAngleDegrees(StartYaw,C->GetActorRotation().Yaw));}
    else {C->SetControls(0,1,0);FinishTest(C);}
}

void ACarLabGameMode::TickStepStudy(ACarPawn* C,float Delta){
    if(!bBenchTestStarted){
        FString Rate;FParse::Value(FCommandLine::Get(),TEXT("CarStudyHz="),Rate);
        if(Rate!=TEXT("120")&&Rate!=TEXT("240")&&Rate!=TEXT("480")){
            auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("CarStudyHz must be exactly 120, 240 or 480 for step_bump."));
            bWroteReport=true;WriteLabTest(TestName,Error,false);return;
        }
        StepStudyChecks=MakeShared<FJsonObject>();
        StepStudyChecks->SetBoolField(TEXT("unsupported_configuration_rejected"),!C->ConfigureExperimentStepStudy(180)&&!C->ConfigureExperimentStepStudy(0));
        C->bTestMode=false;const bool InteractiveRejected=!C->ConfigureExperimentStepStudy(240);C->bTestMode=true;
        StepStudyChecks->SetBoolField(TEXT("interactive_configuration_rejected"),InteractiveRejected);
        const int32 Hz=FCString::Atoi(*Rate);
        StepStudyChecks->SetBoolField(TEXT("requested_step_configured"),C->ConfigureExperimentStepStudy(Hz));
        FString Segments;
        if(FParse::Value(FCommandLine::Get(),TEXT("CarSpatialSegments="),Segments)){
            if((Segments!=TEXT("32")&&Segments!=TEXT("64")&&Segments!=TEXT("128"))||!(TestName==TEXT("spatial_smooth")||TestName==TEXT("phase_smooth")||TestName==TEXT("step_smooth")||FParse::Param(FCommandLine::Get(),TEXT("CarSmoothCourse")))){
                auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("CarSpatialSegments must be exactly 32, 64 or 128 on a smooth step study."));bWroteReport=true;WriteLabTest(TestName,Error,false);return;
            }
            C->bTestMode=false;const bool InteractiveSpatialRejected=!C->ConfigureSmoothSpatialStudy(64);C->bTestMode=true;
            StepStudyChecks->SetBoolField(TEXT("interactive_spatial_configuration_rejected"),InteractiveSpatialRejected);
            StepStudyChecks->SetBoolField(TEXT("unsupported_spatial_configuration_rejected"),!C->ConfigureSmoothSpatialStudy(48));
            StepStudyChecks->SetBoolField(TEXT("requested_spatial_configuration_set"),C->ConfigureSmoothSpatialStudy(FCString::Atoi(*Segments)));
        }else if(TestName==TEXT("spatial_smooth")||TestName==TEXT("phase_smooth")){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("Spatial study needs CarSpatialSegments."));bWroteReport=true;WriteLabTest(TestName,Error,false);return;}
        FString Quarter;
        if(FParse::Value(FCommandLine::Get(),TEXT("CarPhaseQuarter="),Quarter)){
            if(Segments!=TEXT("64")||(Quarter!=TEXT("0")&&Quarter!=TEXT("1")&&Quarter!=TEXT("2")&&Quarter!=TEXT("3"))){
                auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("CarPhaseQuarter must be exactly 0, 1, 2 or 3 with CarSpatialSegments=64."));bWroteReport=true;WriteLabTest(TestName,Error,false);return;
            }
            C->bTestMode=false;const bool InteractivePhaseRejected=!C->ConfigureSmoothEntryPhase(0);C->bTestMode=true;
            StepStudyChecks->SetBoolField(TEXT("interactive_phase_configuration_rejected"),InteractivePhaseRejected);
            StepStudyChecks->SetBoolField(TEXT("unsupported_phase_configuration_rejected"),!C->ConfigureSmoothEntryPhase(4));
            StepStudyChecks->SetBoolField(TEXT("requested_entry_phase_set"),C->ConfigureSmoothEntryPhase(FCString::Atoi(*Quarter)));
        }else if(TestName==TEXT("phase_smooth")){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),TEXT("Phase study needs CarPhaseQuarter."));bWroteReport=true;WriteLabTest(TestName,Error,false);return;}
        if(TestName==TEXT("step_smooth")||TestName==TEXT("spatial_smooth")||TestName==TEXT("phase_smooth")||FParse::Param(FCommandLine::Get(),TEXT("CarSmoothCourse")))C->StartSmoothBumpTest();else C->StartBumpTest();bBenchTestStarted=true;TimingWait=0;
        if(!C->bBenchRunning){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),C->GarageMessage);bWroteReport=true;WriteLabTest(TestName,Error,false);return;}
        if(!Quarter.IsEmpty())StepStudyChecks->SetBoolField(TEXT("active_entry_phase_change_rejected"),!C->ConfigureSmoothEntryPhase(0));
        if(!Segments.IsEmpty())StepStudyChecks->SetBoolField(TEXT("active_spatial_change_rejected"),!C->ConfigureSmoothSpatialStudy(32));
        StepStudyChecks->SetBoolField(TEXT("active_step_change_rejected"),C->bBenchRunning&&!C->ConfigureExperimentStepStudy(Hz==240?480:240));return;
    }
    if(C->bBenchRunning)return;
    TimingWait+=Delta;if(TimingWait<.15f)return;
    bWroteReport=true;auto Report=MakeShared<FJsonObject>();
    const auto Run=C->LastBenchResult;
    if(!Run.IsValid()){Report->SetStringField(TEXT("error"),C->GarageMessage);WriteLabTest(TestName,Report,false);return;}
    const bool Restored=!C->IsExperimentClockActive()&&FApp::UseFixedTimeStep()==bTimingInitialFixed&&FApp::GetFixedDeltaTime()==TimingInitialDelta&&GetWorld()->GetPhysicsScene()->GetSolver()->GetAsyncDeltaTime()==TimingInitialPhysicsDelta;
    StepStudyChecks->SetBoolField(TEXT("actual_clock_and_solver_restored"),Restored);
    StepStudyChecks->SetBoolField(TEXT("normal_clock_resumed"),bTimingInitialFixed?FMath::IsNearlyEqual(double(Delta),TimingInitialDelta,1.e-6):!FApp::UseFixedTimeStep()&&Delta>0);
    FCarBumpTrace Trace;FString Reason;
    StepStudyChecks->SetBoolField(TEXT("samples_checked_and_checksum_verified"),FCarBumpTrace::Load(Run,Trace,Reason)&&Trace.bChecksumVerified);
    const bool FixedStartup=Run->GetObjectField(TEXT("execution_timing"))->GetBoolField(TEXT("prior_fixed_game_tick"));
    StepStudyChecks->SetBoolField(TEXT("study_comparison_respects_startup_policy"),C->AreBenchResultsComparable(Run,Run,Reason)==FixedStartup);
    auto Clone=[&](){FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Run.ToSharedRef(),Writer);TSharedPtr<FJsonObject> Copy;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Copy);return Copy;};
    auto Other=Clone();const auto Conditions=Run->GetObjectField(TEXT("conditions"));
    const double Hz=Conditions->GetNumberField(TEXT("study_step_hz")),OtherHz=Hz==240?480:240;
    auto OC=Other->GetObjectField(TEXT("conditions"));OC->SetNumberField(TEXT("study_step_hz"),OtherHz);OC->SetNumberField(TEXT("game_tick_s"),1/OtherHz);OC->SetNumberField(TEXT("physics_step_s"),1/OtherHz);
    StepStudyChecks->SetBoolField(TEXT("different_step_comparison_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("prior_fixed_game_tick"),!Run->GetObjectField(TEXT("execution_timing"))->GetBoolField(TEXT("prior_fixed_game_tick")));
    StepStudyChecks->SetBoolField(TEXT("different_startup_clock_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->SetNumberField(TEXT("prior_fixed_delta_s"),Run->GetObjectField(TEXT("execution_timing"))->GetNumberField(TEXT("prior_fixed_delta_s"))*2);
    StepStudyChecks->SetBoolField(TEXT("different_fixed_startup_step_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("physics_mode_restored"),false);
    StepStudyChecks->SetBoolField(TEXT("unrestored_study_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->RemoveField(TEXT("solver_observation_count"));
    StepStudyChecks->SetBoolField(TEXT("unobserved_solver_step_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("execution_timing"))->SetNumberField(TEXT("solver_time_advance_max_s"),1./60);
    StepStudyChecks->SetBoolField(TEXT("wrong_observed_solver_step_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();OC=Other->GetObjectField(TEXT("conditions"));OC->SetNumberField(TEXT("study_step_hz"),180);OC->SetNumberField(TEXT("game_tick_s"),1./180);OC->SetNumberField(TEXT("physics_step_s"),1./180);
    StepStudyChecks->SetBoolField(TEXT("unsupported_declared_step_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("conditions"))->SetBoolField(TEXT("numerical_step_study"),false);
    StepStudyChecks->SetBoolField(TEXT("unmarked_study_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();Other->GetObjectField(TEXT("conditions"))->SetStringField(TEXT("clock_policy"),TEXT("unknown_study_policy"));
    StepStudyChecks->SetBoolField(TEXT("unknown_study_policy_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    Other=Clone();OC=Other->GetObjectField(TEXT("conditions"));OC->RemoveField(TEXT("numerical_step_study"));OC->RemoveField(TEXT("study_step_hz"));OC->SetStringField(TEXT("clock_policy"),TEXT("fixed_game_120hz_v1"));OC->SetStringField(TEXT("physics_step_mode"),TEXT("synchronous_120hz_v1"));OC->SetNumberField(TEXT("physics_step_s"),1./120);OC->SetNumberField(TEXT("game_tick_s"),1./120);
    StepStudyChecks->SetBoolField(TEXT("study_production_comparison_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
    bool Spatial=false;Conditions->TryGetBoolField(TEXT("spatial_collision_study"),Spatial);
    if(Spatial){
        StepStudyChecks->SetBoolField(TEXT("actual_production_road_restored"),C->IsSmoothSpatialStudyRestored());
        FString BaseText;TSharedPtr<FJsonObject> Base;FFileHelper::LoadFileToString(BaseText,*(FPaths::ProjectContentDir()/TEXT("Data/smooth_bump_lane.json")));FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BaseText),Base);
        StepStudyChecks->SetBoolField(TEXT("restored_production_geometry_verified"),Base.IsValid()&&C->VerifySmoothBumpGeometry(Base,Reason));
        Other=Clone();Other->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"))->SetNumberField(TEXT("collision_segments"),Conditions->GetObjectField(TEXT("course"))->GetNumberField(TEXT("collision_segments"))==64?128:64);
        StepStudyChecks->SetBoolField(TEXT("different_spatial_resolution_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
        Other=Clone();Other->GetObjectField(TEXT("spatial_execution"))->SetBoolField(TEXT("production_meshes_restored"),false);
        StepStudyChecks->SetBoolField(TEXT("unrestored_spatial_geometry_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    }
    bool Phase=false;Conditions->TryGetBoolField(TEXT("road_entry_phase_study"),Phase);
    if(Phase){
        Other=Clone();const auto Course=Other->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"));Course->SetNumberField(TEXT("road_entry_phase_quarter"),FMath::Fmod(Course->GetNumberField(TEXT("road_entry_phase_quarter"))+1,4));
        StepStudyChecks->SetBoolField(TEXT("different_entry_phase_rejected"),!C->AreBenchResultsComparable(Run,Other,Reason));
        Other=Clone();Other->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"))->SetNumberField(TEXT("road_entry_phase_quarter"),4);
        StepStudyChecks->SetBoolField(TEXT("unsupported_declared_entry_phase_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
        Other=Clone();Other->GetObjectField(TEXT("spatial_execution"))->SetBoolField(TEXT("production_locations_restored"),false);
        StepStudyChecks->SetBoolField(TEXT("unrestored_entry_locations_rejected"),!C->AreBenchResultsComparable(Other,Other,Reason));
    }
    bool Passed=Run->GetBoolField(TEXT("completed"));for(const auto& Pair:StepStudyChecks->Values)Passed&=Pair.Value->AsBool();
    Report->SetObjectField(TEXT("run"),Run.ToSharedRef());Report->SetObjectField(TEXT("checks"),StepStudyChecks.ToSharedRef());Report->SetStringField(TEXT("experiment_report"),C->BenchReportPath);
    Report->SetStringField(TEXT("study_scope"),TEXT("Synchronous game/physics/controller/sampling step study; not an isolated solver-step test or physical calibration."));
    WriteLabTest(TestName,Report,Passed);
}

void ACarLabGameMode::TickTimingTest(ACarPawn* C,float Delta){
    int32 Requested=2;FParse::Value(FCommandLine::Get(),TEXT("CarTimingRuns="),Requested);
    const bool Cancel=FParse::Param(FCommandLine::Get(),TEXT("CarTimingCancel"));
    const bool Mutate=FParse::Param(FCommandLine::Get(),TEXT("CarTimingMutate"));
    const bool Lifecycle=FParse::Param(FCommandLine::Get(),TEXT("CarTimingLifecycle"));
    TimingWait+=Delta;
    if(bTimingWaitingForRestore){
        // Let the engine return to its previous wall clock for several frames.
        if(TimingWait<.15f)return;
        auto Run=TimingRuns.Last()->AsObject();
        const bool Restored=!C->IsExperimentClockActive()&&FApp::UseFixedTimeStep()==bTimingInitialFixed&&FApp::GetFixedDeltaTime()==TimingInitialDelta;
        const bool PhysicsRestored=GetWorld()->GetPhysicsScene()->GetSolver()->GetAsyncDeltaTime()==TimingInitialPhysicsDelta;
        const bool Resumed=bTimingInitialFixed?FMath::IsNearlyEqual(double(Delta),TimingInitialDelta,1.e-6):!FApp::UseFixedTimeStep()&&Delta>0;
        Run->SetBoolField(TEXT("test_clock_restored"),Restored&&PhysicsRestored);Run->SetBoolField(TEXT("test_physics_mode_restored"),PhysicsRestored);Run->SetBoolField(TEXT("normal_game_clock_resumed"),Resumed);Run->SetNumberField(TEXT("resumed_game_tick_s"),Delta);
        bTimingWaitingForRestore=false;bBenchTestStarted=false;TimingWait=0;
        C->OpenGarage();
        if(TimingRuns.Num()>=Requested){
            bool Pass=true;for(const auto& V:TimingRuns){const auto R=V->AsObject();Pass&=R->GetBoolField(TEXT("completed"))!=bool(Cancel||Mutate)&&R->GetBoolField(TEXT("test_clock_restored"))&&R->GetBoolField(TEXT("normal_game_clock_resumed"))&&R->GetObjectField(TEXT("execution_timing"))->GetBoolField(TEXT("clock_restored"));}
            auto Report=MakeShared<FJsonObject>();Report->SetArrayField(TEXT("runs"),TimingRuns);Report->SetBoolField(TEXT("cancel_test"),Cancel);
            Report->SetNumberField(TEXT("requested_wall_fps"),TimingWallFPS);Report->SetNumberField(TEXT("measured_wall_fps"),TimingWallTicks/TimingWallDtSum);
            bWroteReport=true;WriteLabTest(TestName,Report,Pass);
        }
        return;
    }
    if(!bBenchTestStarted){
        const float Wait=TimingRuns.IsEmpty()?1.37f:1.113f;
        if(TimingWait<Wait)return;
        if(TestName==TEXT("timing_bump"))C->StartBumpTest();else C->StartBench();
        bBenchTestStarted=true;bBounced=false;TimingWait=0;return;
    }
    if(Cancel&&TimingWait>2&&C->bBenchRunning)C->OpenGarage();
    if(Mutate&&TimingWait>2&&C->bBenchRunning&&!bBounced){
        bBounced=true;auto Handle=MakeShared<FDelegateHandle>();
        *Handle=FCoreDelegates::OnEndFrame.AddLambda([Handle](){FApp::SetUseFixedTimeStep(false);FCoreDelegates::OnEndFrame.Remove(*Handle);});
    }
    if(Lifecycle&&TimingWait>2&&C->bBenchRunning){
        C->Destroy();auto Report=MakeShared<FJsonObject>();
        const bool Saved=C->LastBenchResult.IsValid()&&!C->LastBenchResult->GetBoolField(TEXT("completed"))&&IFileManager::Get().FileExists(*C->BenchReportPath);
        Report->SetBoolField(TEXT("destroyed_actor_incomplete_run_saved"),Saved);
        const bool PriorFixed=bTimingInitialFixed;const double PriorDelta=TimingInitialDelta,PriorPhysicsDelta=TimingInitialPhysicsDelta;const FString Name=TestName;TWeakObjectPtr<UWorld> World=GetWorld();
        auto Handle=MakeShared<FDelegateHandle>();bWroteReport=true;
        *Handle=FCoreDelegates::OnBeginFrame.AddLambda([Report,Saved,PriorFixed,PriorDelta,PriorPhysicsDelta,World,Name,Handle](){
            const bool Restored=FApp::UseFixedTimeStep()==PriorFixed&&FApp::GetFixedDeltaTime()==PriorDelta&&World.IsValid()&&World->GetPhysicsScene()->GetSolver()->GetAsyncDeltaTime()==PriorPhysicsDelta;
            Report->SetBoolField(TEXT("destroyed_actor_clock_restored"),Restored);WriteLabTest(Name,Report,Restored&&Saved);FCoreDelegates::OnBeginFrame.Remove(*Handle);
        });return;
    }
    if(!C->bBenchRunning){
        if(!C->LastBenchResult.IsValid()){auto Error=MakeShared<FJsonObject>();Error->SetStringField(TEXT("error"),C->GarageMessage);bWroteReport=true;WriteLabTest(TestName,Error,false);return;}
        TimingRuns.Add(MakeShared<FJsonValueObject>(C->LastBenchResult));bTimingWaitingForRestore=true;TimingWait=0;
    }
}
void ACarLabGameMode::FinishTest(ACarPawn* C){
    bWroteReport=true;auto O=MakeShared<FJsonObject>();
    float Sum=0;TArray<TSharedPtr<FJsonValue>> Loads;
    for(float F:SettledLoads){Sum+=F;Loads.Add(MakeShared<FJsonValueNumber>(F));}
    const float Front=Sum>0?(SettledLoads[0]+SettledLoads[1])/Sum:0;
    const float Weight=C->VehicleMassKg*9.80665f;
    O->SetStringField(TEXT("test"),TestName);O->SetNumberField(TEXT("mass_kg"),C->GetMesh()->GetMass());
    O->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
    O->SetObjectField(TEXT("setup"),C->SetupJson());
    O->SetNumberField(TEXT("expected_weight_N"),Weight);O->SetArrayField(TEXT("settled_loads_N"),Loads);
    O->SetNumberField(TEXT("settled_load_sum_N"),Sum);O->SetNumberField(TEXT("measured_front_fraction"),Front);
    O->SetNumberField(TEXT("expected_front_fraction"),C->FrontWeightFraction);
    O->SetNumberField(TEXT("bounce_range_cm"),BounceMax-BounceMin);O->SetNumberField(TEXT("max_speed_m_s"),MaxSpeed);
    O->SetNumberField(TEXT("brake_start_speed_m_s"),BrakeStartSpeed);O->SetNumberField(TEXT("brake_end_speed_m_s"),BrakeEndSpeed);
    O->SetNumberField(TEXT("turn_yaw_deg"),TurnYaw);O->SetNumberField(TEXT("distance_m"),(C->GetActorLocation()-DriveStart).Size2D()/100);
    FVector COM=C->GetMesh()->GetComponentTransform().InverseTransformPosition(C->GetMesh()->GetCenterOfMass());
    O->SetArrayField(TEXT("actual_local_COM_cm"),{MakeShared<FJsonValueNumber>(COM.X),MakeShared<FJsonValueNumber>(COM.Y),MakeShared<FJsonValueNumber>(COM.Z)});
    bool Pass=FMath::Abs(Sum/Weight-1)<.07f&&FMath::Abs(Front-C->FrontWeightFraction)<.03f&&MaxSpeed>5&&BrakeEndSpeed<1&&TurnYaw>10&&(BounceMax-BounceMin)>5;
    O->SetBoolField(TEXT("passed"),Pass);
    FString Data;auto Writer=TJsonWriterFactory<>::Create(&Data);FJsonSerializer::Serialize(O,Writer);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");IFileManager::Get().MakeDirectory(*Dir,true);
    FString ReportPath=Dir/(TestName+TEXT(".json"));
    FParse::Value(FCommandLine::Get(),TEXT("CarReportPath="),ReportPath);
    FFileHelper::SaveStringToFile(Data,*ReportPath);
    UE_LOG(LogTemp,Display,TEXT("CAR_TEST_RESULT %s"),*Data);
    FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);
}

void ACarLabGameMode::TickAudioTest(ACarPawn* Car)
{
    FAudioDevice* Device = GetWorld()->GetAudioDeviceRaw();
    const UCarDrivingAudio* Sound = Car->FindComponentByClass<UCarDrivingAudio>();
    if (!Device || !Sound || !Sound->IsPlaying())
    {
        auto Report = MakeShared<FJsonObject>();
        Report->SetStringField(TEXT("error"), TEXT("The vehicle audio voice must be playing on an active mixer."));
        bWroteReport = true;
        WriteLabTest(TestName, Report, false);
        return;
    }
    // Measure the final mix after each state settles, allowing for device buffering.
    auto StopAndMeasure = [Device](float& Peak)
    {
        float Channels = 0, SampleRate = 0;
        const auto& Samples = Device->StopRecording(nullptr, Channels, SampleRate);
        double SumSquares = 0;
        Peak = 0;
        if (Channels < 1 || SampleRate <= 0 || Samples.Num() < SampleRate * Channels * .15f)
            return 0.f;
        for (float Sample : Samples)
        {
            if (!FMath::IsFinite(Sample)) return 0.f;
            SumSquares += double(Sample) * Sample;
            Peak = FMath::Max(Peak, FMath::Abs(Sample));
        }
        return float(FMath::Sqrt(SumSquares / Samples.Num()));
    };
    if (WorkflowStage == 0)
    {
        Car->OpenGarage();
        ++WorkflowStage;
    }
    else if (WorkflowStage == 1 && Elapsed >= 1.f)
    {
        Device->StartRecording(nullptr, 1.f);
        ++WorkflowStage;
    }
    else if (WorkflowStage == 2 && Elapsed >= 2.f)
    {
        float Peak;
        GarageAudioRms = StopAndMeasure(Peak);
        Car->DrivePad();
        Car->SetControls(.85f, 0, 0);
        ++WorkflowStage;
    }
    else if (WorkflowStage == 3 && Elapsed >= 5.f)
    {
        Device->StartRecording(nullptr, 1.f);
        ++WorkflowStage;
    }
    else if (WorkflowStage == 4 && Elapsed >= 6.f)
    {
        float Peak;
        const float DrivingRms = StopAndMeasure(Peak);
        const float Rpm = Car->Movement()->GetEngineRotationSpeed();
        auto Report = MakeShared<FJsonObject>();
        Report->SetNumberField(TEXT("garage_idle_rms"), GarageAudioRms);
        Report->SetNumberField(TEXT("acceleration_rms"), DrivingRms);
        Report->SetNumberField(TEXT("acceleration_peak"), Peak);
        Report->SetNumberField(TEXT("engine_rpm"), Rpm);
        const bool Passed = GarageAudioRms > .001f && DrivingRms > GarageAudioRms * 1.5f && Peak < .99f
            && Rpm > Car->Movement()->EngineSetup.EngineIdleRPM && Car->Movement()->GetForwardSpeed() > 200.f;
        bWroteReport = true;
        WriteLabTest(TestName, Report, Passed);
    }
}

void ACarLabGameMode::WriteLabTest(const FString& Name,TSharedRef<FJsonObject> Data,bool Passed){
    Data->SetStringField(TEXT("test"),Name);Data->SetBoolField(TEXT("passed"),Passed);
    FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Data,Writer);
    FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");IFileManager::Get().MakeDirectory(*Dir,true);
    FString ReportPath=Dir/(Name+TEXT(".json"));
    FParse::Value(FCommandLine::Get(),TEXT("CarReportPath="),ReportPath);
    FFileHelper::SaveStringToFile(Text,*ReportPath);
    UE_LOG(LogTemp,Display,TEXT("CAR_TEST_RESULT %s"),*Text);
    FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
}
void ACarLabGameMode::TickCircuitHandlingTest(ACarPawn* C)
{
    auto* M=C->Movement();
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->DriveTrack();
        // Match a calibrated steering wheel. No AI line following or correction.
        M->SteeringInputRate.InputCurveFunction=EInputFunctionType::LinearFunction;
        WorkflowReference->SetNumberField(TEXT("peak_torque_nm"),M->EngineSetup.MaxTorque);
    }
    const float Speed=M->GetForwardSpeed()*.01f;
    if (!WorkflowStage && Elapsed<20.f) {
        const float Error=26.f-Speed;
        C->SetControls(Elapsed>.75f ? .2f+.6f*Error : 0.f,-.25f*Error,0);
        if (C->GetActorLocation().X<44500.f) return;
        WorkflowReference->SetNumberField(TEXT("entry_speed_kmh"),Speed*3.6f);
        StartYaw=C->GetActorRotation().Yaw;
        WorkflowStage=1;
        Elapsed=0.f;
    }
    // Brake into the first right, get back on power and unwind the wheel.
    // A spinning car keeps rotating long after the driver has straightened up.
    const float Lock=.21f*FMath::SmoothStep(0.f,.7f,Elapsed)*(1.f-FMath::SmoothStep(1.6f,2.4f,Elapsed));
    C->SetControls(Elapsed>=1.f && Elapsed<2.4f ? 1.f : 0.f,Elapsed<.5f ? .65f : 0.f,Lock);
    const float RearSlip=FMath::Max(C->ReadCorner(2).SlipDeg,C->ReadCorner(3).SlipDeg);
    AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,RearSlip);
    AITestMaxError=FMath::Max(AITestMaxError,C->CrossTrackErrorM);
    TurnYaw=FMath::FindDeltaAngleDegrees(StartYaw,float(C->GetActorRotation().Yaw));
    if (Elapsed<3.1f) return;
    const float YawRate=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    WorkflowReference->SetNumberField(TEXT("peak_rear_slip_deg"),AIPeakSlipDeg);
    WorkflowReference->SetNumberField(TEXT("max_lateral_error_m"),AITestMaxError);
    WorkflowReference->SetNumberField(TEXT("heading_change_deg"),TurnYaw);
    WorkflowReference->SetNumberField(TEXT("exit_yaw_rate_deg_s"),YawRate);
    WorkflowReference->SetNumberField(TEXT("exit_speed_kmh"),Speed*3.6f);
    bWroteReport=true;
    WriteLabTest(TestName,WorkflowReference.ToSharedRef(),C->bOnCircuit && WorkflowStage==1 &&
        TurnYaw>20.f && TurnYaw<60.f && AITestMaxError<6.f && AIPeakSlipDeg<8.f && YawRate<5.f && Speed>14.f);
}

void ACarLabGameMode::FinishAITest(ACarPawn* C){
    bWroteReport=true;C->SelectCircuitDriver(ECarCircuitDriver::Human);C->SetControls(0,1,0);
    auto O=MakeShared<FJsonObject>();O->SetNumberField(TEXT("completed_laps"),C->CompletedLaps);
    O->SetNumberField(TEXT("lap_time_s"),C->LastLapTime);O->SetNumberField(TEXT("max_lateral_error_m"),AITestMaxError);
    O->SetNumberField(TEXT("max_speed_m_s"),MaxSpeed);O->SetNumberField(TEXT("elapsed_s"),Elapsed);
    O->SetNumberField(TEXT("track_progress"),C->TrackProgress);O->SetObjectField(TEXT("setup"),C->SetupJson());
    O->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
    if(TestName.StartsWith(TEXT("ai_limit"))){
        O->SetNumberField(TEXT("standing_lap_s"),AIFirstLap);
        O->SetNumberField(TEXT("corner_time_s"),AICornerTime);
        O->SetNumberField(TEXT("mean_corner_speed_kmh"),AICornerSpeedSum*3.6f/FMath::Max(.01f,AICornerTime));
        O->SetNumberField(TEXT("peak_speed_times_yaw_rate_g"),AIMaxCornerG);
        O->SetNumberField(TEXT("max_axle_slip_deg"),AIPeakSlipDeg);
        O->SetNumberField(TEXT("corner_slip_above_one_degree_s"),AIGripTime);
        O->SetNumberField(TEXT("backoff_s"),AIBackoffTime);
        O->SetNumberField(TEXT("braking_s"),AIBrakingTime);
        WriteLabTest(TestName,O,C->CompletedLaps>=2&&AITestMaxError<4.5f&&MaxSpeed>16&&AIFirstLap<85
            && AIGripTime>1 && AIBackoffTime>1 && AIBrakingTime>1);
    } else WriteLabTest(TestName,O,C->CompletedLaps>=1&&AITestMaxError<4&&MaxSpeed>8&&C->LastLapTime>50);
}
void ACarLabGameMode::FinishGarageTest(ACarPawn* C){
    bWroteReport=true;
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");IFileManager::Get().MakeDirectory(*Dir,true);
    FString Path=Dir/TEXT("garage_roundtrip.json");
    C->DriverAids={ECarAssist::Low,ECarAssist::Off};
    C->TireType=ECarTire::Street;
    C->DirtBalance=EDirtBalance::Loose;
    C->FrontBiasPct=57;
    C->bRaceHill=false;
    C->VehicleMassKg=1280;C->FrontWeightFraction=.62f;C->FrontSpringRate=65000;C->RearDampingRatio=.6f;
    bool Saved=C->SaveSetupFile(Path);
    C->FrontBiasPct=0;
    C->DirtBalance=EDirtBalance::Stable;
    C->bRaceHill=true;
    C->DriverAids={};
    C->TireType=ECarTire::Dirt;
    C->VehicleMassKg=900;C->FrontWeightFraction=.4f;C->FrontSpringRate=20000;C->RearDampingRatio=.2f;
    bool Loaded=C->LoadSetupFile(Path);
    bool Match=Loaded&&FMath::IsNearlyEqual(C->VehicleMassKg,1280.f)&&FMath::IsNearlyEqual(C->FrontWeightFraction,.62f)&&FMath::IsNearlyEqual(C->FrontSpringRate,65000.f)&&FMath::IsNearlyEqual(C->RearDampingRatio,.6f);
    Match&=C->DriverAids.Traction==ECarAssist::Low && C->DriverAids.ABS==ECarAssist::Off;
    Match&=C->TireType==ECarTire::Street && C->FrontBiasPct==57;
    Match&=C->DirtBalance==EDirtBalance::Loose && !C->bRaceHill;
    auto Invalid=C->SetupJson();Invalid->GetObjectField(TEXT("parameters"))->SetNumberField(TEXT("mass_kg"),99999);
    FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Invalid,Writer);
    FString BadPath=Dir/TEXT("garage_invalid.json");FFileHelper::SaveStringToFile(Text,*BadPath);
    bool Rejected=!C->LoadSetupFile(BadPath)&&FMath::IsNearlyEqual(C->VehicleMassKg,1280.f)&&FMath::IsNearlyEqual(C->FrontWeightFraction,.62f);
    auto Setup=C->SetupJson();
    Setup->GetObjectField(TEXT("driver_aids"))->SetStringField(TEXT("abs"),TEXT("Auto"));
    Setup->GetObjectField(TEXT("parameters"))->SetNumberField(TEXT("mass_kg"),900);
    Rejected&=!C->LoadSetupJson(Setup) && C->VehicleMassKg==1280 && C->DriverAids.ABS==ECarAssist::Off;
    Setup=C->SetupJson();
    Setup->SetStringField(TEXT("tire_type"),TEXT("Unknown"));
    Setup->GetObjectField(TEXT("parameters"))->SetNumberField(TEXT("mass_kg"),900);
    Rejected&=!C->LoadSetupJson(Setup) && C->TireType==ECarTire::Street && C->VehicleMassKg==1280;
    Setup=C->SetupJson();
    Setup->SetStringField(TEXT("dirt_balance"),TEXT("Unknown"));
    Setup->SetStringField(TEXT("car"),TEXT("670 HP"));
    Rejected&=!C->LoadSetupJson(Setup) && C->DirtBalance==EDirtBalance::Loose && !C->bRaceHill;
    Setup->RemoveField(TEXT("dirt_balance"));
    Setup->RemoveField(TEXT("car"));
    Setup->RemoveField(TEXT("tire_type"));
    Setup->RemoveField(TEXT("driver_aids"));
    Setup->GetObjectField(TEXT("parameters"))->SetNumberField(TEXT("brake_bias_front_pct"),101);
    Rejected&=!C->LoadSetupJson(Setup) && C->FrontBiasPct==57;
    Setup->GetObjectField(TEXT("parameters"))->RemoveField(TEXT("brake_bias_front_pct"));
    const bool Legacy=C->LoadSetupJson(Setup) && C->DirtBalance==EDirtBalance::Sport && !C->bRaceHill && C->DriverAids.Traction==ECarAssist::Auto && C->DriverAids.ABS==ECarAssist::High && C->TireType==ECarTire::Racing;
    const bool AutoBias=C->FrontBiasPct==0;
    C->ExportDesignRequest();
    C->SetupSlot=1;
    C->ApplyPreset(3);
    C->VehicleMassKg=1200;
    C->SaveSetup();
    const bool FactoryName=C->SlotSummary[1]==TEXT("Snow & Ice / Stable");
    C->VehicleMassKg=1300;
    C->RenameSetup(TEXT("  Winter / Practice  "));
    const bool Renamed=C->SlotSummary[1]==TEXT("Winter / Practice") && C->VehicleMassKg==1300;
    C->ToggleStartupSetup();
    C->RestoreBaseline();
    C->SetupSlot=0;
    C->StartupSlot=INDEX_NONE;
    C->LoadStartupSetup();
    const bool Startup=C->SetupSlot==1 && C->StartupSlot==1 && C->VehicleMassKg==1200 &&
        C->SetupTitle==TEXT("Winter / Practice") && C->FrontBiasPct==58 && C->TireType==ECarTire::Dirt;
    C->ToggleStartupSetup();
    C->VehicleMassKg=1300;
    C->LoadStartupSetup();
    const bool Cleared=C->StartupSlot==INDEX_NONE && C->VehicleMassKg==1300;
    const FString ProfilePath=Dir/TEXT("Setups/Garage.json");
    const bool InvalidProfileWritten=FFileHelper::SaveStringToFile(TEXT("{\"schema_version\":1,\"startup_slot\":2.5}"),*ProfilePath);
    C->LoadStartupSetup();
    const bool InvalidProfileIgnored=InvalidProfileWritten && C->StartupSlot==INDEX_NONE && C->VehicleMassKg==1300;
    auto O=MakeShared<FJsonObject>();O->SetBoolField(TEXT("saved"),Saved);O->SetBoolField(TEXT("roundtrip_matched"),Match);
    O->SetBoolField(TEXT("preset_name_saved"),FactoryName);
    O->SetBoolField(TEXT("rename_preserves_tuning"),Renamed);
    O->SetBoolField(TEXT("startup_loads_named_slot"),Startup);
    O->SetBoolField(TEXT("startup_can_be_cleared"),Cleared);
    O->SetBoolField(TEXT("invalid_startup_ignored"),InvalidProfileIgnored);
    O->SetBoolField(TEXT("invalid_file_rejected_without_changes"),Rejected);
    O->SetBoolField(TEXT("legacy_setup_loads_default_aids"),Legacy);
    O->SetStringField(TEXT("setup_test_file"),FPaths::ConvertRelativePathToFull(Path));
    WriteLabTest(TestName,O,Saved&&Match&&Rejected&&Legacy&&AutoBias&&FactoryName&&Renamed&&Startup&&Cleared&&InvalidProfileIgnored);
}

void ACarLabGameMode::FinishHistoryTest(ACarPawn* C){
    bWroteReport=true;
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests/history_fixture");
    const FString AId=TEXT("0000000000000000000000000000000A"),BId=TEXT("0000000000000000000000000000000B");
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto Save=[&](const FString& Name,TSharedRef<FJsonObject> Object){FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Object,Writer);return FFileHelper::SaveStringToFile(Text,*(Dir/Name));};
    auto Fixture=[&](const FString& Id,const FString& Date,float Mass,const FString& Origin){
        auto O=MakeShared<FJsonObject>();O->SetNumberField(TEXT("schema_version"),1);O->SetBoolField(TEXT("synthetic_parser_fixture"),true);
        O->SetStringField(TEXT("protocol"),TEXT("straight_bench_v1"));O->SetStringField(TEXT("run_id"),Id);O->SetStringField(TEXT("created_utc"),Date);
        O->SetStringField(TEXT("engine_version"),TEXT("history-test"));O->SetStringField(TEXT("track_revision"),TEXT("fixture"));
        O->SetStringField(TEXT("run_origin"),Origin);O->SetBoolField(TEXT("completed"),true);
        auto Setup=C->SetupJson();Setup->GetObjectField(TEXT("parameters"))->SetNumberField(TEXT("mass_kg"),Mass);O->SetObjectField(TEXT("setup"),Setup);
        auto Conditions=C->BenchProtocolConditions();Conditions->SetBoolField(TEXT("fixed_game_tick"),true);Conditions->SetNumberField(TEXT("game_tick_s"),1./120);O->SetObjectField(TEXT("conditions"),Conditions);
        auto M=MakeShared<FJsonObject>();M->SetBoolField(TEXT("target_speed_reached"),true);M->SetBoolField(TEXT("stopped"),true);
        M->SetNumberField(TEXT("zero_to_40_kmh_s"),2);M->SetNumberField(TEXT("braking_distance_m"),10);M->SetNumberField(TEXT("brake_entry_speed_kmh"),40);M->SetNumberField(TEXT("bounce_recovery_s"),.7);
        M->SetArrayField(TEXT("static_corner_loads_n"),{MakeShared<FJsonValueNumber>(1),MakeShared<FJsonValueNumber>(1),MakeShared<FJsonValueNumber>(1),MakeShared<FJsonValueNumber>(1)});
        O->SetObjectField(TEXT("metrics"),M);return O;
    };
    if(TestName==TEXT("history_write")){
        auto A=Fixture(AId,TEXT("2026-01-01T00:00:00Z"),1120,TEXT("garage"));
        auto B=Fixture(BId,TEXT("2026-01-02T00:00:00Z"),1400,TEXT("garage"));
        bool Saved=Save(TEXT("a.json"),A)&&Save(TEXT("b.json"),B)&&Save(TEXT("batch.json"),Fixture(TEXT("0000000000000000000000000000000C"),TEXT("2026-01-03T00:00:00Z"),1300,TEXT("batch")));
        auto Bad=Fixture(TEXT("0000000000000000000000000000000D"),TEXT("2026-01-04T00:00:00Z"),99999,TEXT("garage"));Save(TEXT("bad_setup.json"),Bad);
        FFileHelper::SaveStringToFile(TEXT("{broken"),*(Dir/TEXT("broken.json")));
        C->bHistoryIncludeBatch=false;C->RefreshBenchHistory(Dir);C->bHistoryOpen=true;
        // Save reference A and selection B; another native process must read it.
        bool Filtered=C->BenchHistory.Num()==2;
        C->BenchHistorySelection=0;C->SelectBenchHistory(1);C->PinBenchReference();C->SelectBenchHistory(1);C->SaveBenchHistorySelection();
        FString Reason;bool Compatible=C->AreBenchResultsComparable(A,B,Reason);
        B->GetObjectField(TEXT("conditions"))->SetNumberField(TEXT("game_tick_s"),1./60);
        bool TimingRejected=!C->AreBenchResultsComparable(A,B,Reason);
        B->GetObjectField(TEXT("conditions"))->SetNumberField(TEXT("game_tick_s"),1./120);B->SetBoolField(TEXT("completed"),false);
        bool IncompleteRejected=!C->AreBenchResultsComparable(A,B,Reason);
        B->SetBoolField(TEXT("completed"),true);B->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("zero_to_40_kmh_s"),std::numeric_limits<double>::infinity());
        bool NonfiniteRejected=!C->IsBenchResultValid(B);
        auto O=MakeShared<FJsonObject>();O->SetBoolField(TEXT("valid_records_loaded_and_bad_files_skipped"),Filtered);
        O->SetBoolField(TEXT("matching_conditions_comparable"),Compatible);O->SetBoolField(TEXT("different_control_timing_rejected"),TimingRejected);
        O->SetBoolField(TEXT("incomplete_run_rejected_for_comparison"),IncompleteRejected);O->SetBoolField(TEXT("nonfinite_metric_rejected"),NonfiniteRejected);
        WriteLabTest(TestName,O,Saved&&Filtered&&Compatible&&TimingRejected&&IncompleteRejected&&NonfiniteRejected);return;
    }
    C->RefreshBenchHistory(Dir);C->bHistoryOpen=true;
    const auto Selected=C->SelectedBenchResult();
    const bool Restored=C->BenchHistory.Num()==2&&Selected.IsValid()&&C->BenchReference.IsValid()&&Selected->GetStringField(TEXT("run_id"))==BId&&C->BenchReference->GetStringField(TEXT("run_id"))==AId;
    C->ToggleBenchHistoryFilter();bool All=C->BenchHistory.Num()==3;C->ToggleBenchHistoryFilter();
    C->LoadSelectedBenchSetup();bool Loaded=FMath::IsNearlyEqual(C->VehicleMassKg,1400.f)&&!C->bHistoryOpen;
    auto O=MakeShared<FJsonObject>();O->SetBoolField(TEXT("selection_and_reference_restored_in_new_process"),Restored);
    O->SetBoolField(TEXT("batch_filter_works"),All);O->SetBoolField(TEXT("recorded_setup_loaded"),Loaded);
    WriteLabTest(TestName,O,Restored&&All&&Loaded);
}
