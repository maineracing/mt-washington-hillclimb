#include "CarLab.h"
#include "CarMovement.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/EngineVersion.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PBDRigidsSolver.h"
#include "Serialization/JsonSerializer.h"
#include "PhysicsEngine/PhysicsSettings.h"

namespace {
constexpr float TargetMps=40.f/3.6f;
constexpr float StopMps=.1f;
}

void ACarPawn::StartBench() {
    CancelBench();
    BeginExperimentClock();
    DrivePad();
    Bench=FCarBenchState();
    Bench.RunId=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Bench.Setup=SetupJson();
    Bench.ExpectedLoadsN=ExpectedStaticLoadsN();
    Bench.FrontFrequencyHz=EstimatedAxleFrequencyHz(true);
    Bench.RearFrequencyHz=EstimatedAxleFrequencyHz(false);
    Bench.SimulationStartS=GetWorld()->GetTimeSeconds();
    Bench.SetupRevision=SetupRevision;
    Bench.Phase=FCarBenchState::EPhase::Settle;
    bBenchRunning=true;
    BenchStatus=TEXT("Settling / measuring static corner loads");
    SetControls(0,0,0);
}

void ACarPawn::CancelBench() {
    if(bBenchRunning)FinishBench(false,TEXT("Cancelled by driver"));
}

void ACarPawn::UpdateBench(float Delta) {
    if(!bBenchRunning)return;
    if(!CheckExperimentTick(Delta))return;
    if(Bench.bSkidpad){UpdateSkidpadTest(Delta);return;}
    if(Bench.bBumpLane){UpdateBumpTest(Delta);return;}
    using Phase=FCarBenchState::EPhase;
    Bench.Time+=Delta;
    Bench.TotalTime+=Delta;
    const FVector Position=GetActorLocation();
    const float Speed=GetMesh()->GetPhysicsLinearVelocity().Size2D()/100;
    const auto ReturnToGarage=[&](){if(!bTestMode)OpenGarage();};
    if(Bench.TotalTime>60) {
        FinishBench(false,TEXT("Protocol timed out"));
        ReturnToGarage();return;
    }
    switch(Bench.Phase) {
    case Phase::Settle:
        SetControls(0,0,0);
        if(Bench.Time>=3) {
            Bench.LoadTime+=Delta;
            Bench.RestHeight+=Position.Z*Delta;
            for(int I=0;I<4;++I)Bench.LoadIntegral[I]+=Movement()->GetWheelState(I).SpringForce/100*Delta;
        }
        if(Bench.Time>=4) {
            Bench.RestHeight/=Bench.LoadTime;
            for(double& Load:Bench.LoadIntegral)Load/=Bench.LoadTime;
            Bounce();
            Bench.Phase=Phase::Bounce;Bench.Time=0;
            BenchStatus=TEXT("12 cm release / measuring suspension recovery");
        }
        break;
    case Phase::Bounce: {
        SetControls(0,0,0);
        const float DisplacementCm=Position.Z-Bench.RestHeight;
        Bench.BouncePeakCm=FMath::Max(Bench.BouncePeakCm,DisplacementCm);
        Bench.BounceMinCm=FMath::Min(Bench.BounceMinCm,DisplacementCm);
        const bool Stable=FMath::Abs(DisplacementCm)<.5f&&FMath::Abs(GetMesh()->GetPhysicsLinearVelocity().Z)<3;
        Bench.StableTime=Stable&&Bench.Time>.25f?Bench.StableTime+Delta:0;
        if(Bench.StableTime>=.5f&&Bench.BounceRecoveryS<0)Bench.BounceRecoveryS=Bench.Time-Bench.StableTime;
        if(Bench.Time>=5) {
            Bench.Phase=Phase::Accelerate;Bench.Time=0;Bench.StableTime=0;
            Bench.AccelerationStart=Position;Bench.PreviousSpeed=Speed;
            BenchStatus=TEXT("Full throttle / target 40 km/h");
        }
        break;
    }
    case Phase::Accelerate:
        SetControls(1,0,0);
        if(FMath::Abs(Position.Y-Bench.AccelerationStart.Y)>100){
            FinishBench(false,TEXT("Left the straight test lane by more than 1 m"));
            ReturnToGarage();return;
        }
        if(Speed>=TargetMps||Bench.Time>=20||Position.X-Bench.AccelerationStart.X>=10000) {
            Bench.bReachedSpeed=Speed>=TargetMps;
            Bench.AccelerationS=Bench.Time;
            // Interpolate the sampled speed crossing for the acceleration time.
            if(Bench.bReachedSpeed&&Speed>Bench.PreviousSpeed)
                Bench.AccelerationS-=Delta*FMath::Clamp((Speed-TargetMps)/(Speed-Bench.PreviousSpeed),0.f,1.f);
            Bench.BrakeEntryMps=Speed;Bench.BrakeStart=Position;
            Bench.Phase=Phase::Brake;Bench.Time=0;Bench.StableTime=0;
            SetControls(0,1,0);
            BenchStatus=TEXT("Full service brake / measuring stop distance");
        }
        Bench.PreviousSpeed=Speed;
        break;
    case Phase::Brake:
        SetControls(0,1,0);
        if(FMath::Abs(Position.Y-Bench.AccelerationStart.Y)>100){
            FinishBench(false,TEXT("Left the straight test lane by more than 1 m"));
            ReturnToGarage();return;
        }
        if(Speed>StopMps)Bench.bStopped=false;
        if(!Bench.bStopped&&Speed<=StopMps) {
            Bench.bStopped=true;Bench.BrakeTimeS=Bench.Time;
            Bench.BrakeDistanceM=FMath::Max(0.,(Position.X-Bench.BrakeStart.X)/100);
        }
        Bench.StableTime=Speed<=StopMps?Bench.StableTime+Delta:0;
        if(Bench.StableTime>=.5f||Bench.Time>=12) {
            FinishBench(Bench.StableTime>=.5f,Bench.StableTime>=.5f?TEXT("Completed"):TEXT("Did not stop within 12 seconds"));
            ReturnToGarage();
        }
        break;
    default:break;
    }
}

TSharedRef<FJsonObject> ACarPawn::BenchProtocolConditions() const {
    auto Protocol=MakeShared<FJsonObject>();
    Protocol->SetNumberField(TEXT("target_speed_kmh"),40);
    Protocol->SetNumberField(TEXT("stop_threshold_m_s"),StopMps);
    Protocol->SetNumberField(TEXT("bounce_release_cm"),12);
    Protocol->SetNumberField(TEXT("settle_duration_s"),4);
    Protocol->SetNumberField(TEXT("bounce_observation_s"),5);
    Protocol->SetNumberField(TEXT("bounce_height_tolerance_cm"),.5);
    Protocol->SetNumberField(TEXT("bounce_vertical_speed_tolerance_cm_s"),3);
    Protocol->SetNumberField(TEXT("bounce_stable_hold_s"),.5);
    Protocol->SetNumberField(TEXT("throttle_command"),1);
    Protocol->SetNumberField(TEXT("brake_command"),1);
    Protocol->SetNumberField(TEXT("lane_departure_limit_m"),1);
    Protocol->SetNumberField(TEXT("gravity_m_s2"),-GetWorld()->GetGravityZ()/100);
    Protocol->SetStringField(TEXT("speed_measurement"),TEXT("chassis horizontal world velocity magnitude"));
    AddExperimentClockConditions(Protocol);
    return Protocol;
}

TSharedRef<FJsonObject> ACarPawn::CreateExperimentResult(const FString& Protocol,bool Completed,const FString& Reason,const TSharedRef<FJsonObject>& Conditions) const {
    auto Result=MakeShared<FJsonObject>();
    Result->SetNumberField(TEXT("schema_version"),1);
    Result->SetStringField(TEXT("protocol"),Protocol);
    Result->SetStringField(TEXT("run_id"),Bench.RunId);
    Result->SetStringField(TEXT("created_utc"),FDateTime::UtcNow().ToIso8601());
    Result->SetStringField(TEXT("run_origin"),bTestMode?TEXT("batch"):TEXT("garage"));
    Result->SetStringField(TEXT("engine_version"),FEngineVersion::Current().ToString());
    Result->SetStringField(TEXT("track_revision"),TEXT("facility-0.2.0"));
    Result->SetObjectField(TEXT("setup"),Bench.Setup.ToSharedRef());
    Result->SetNumberField(TEXT("setup_revision"),Bench.SetupRevision);
    Result->SetNumberField(TEXT("simulation_start_s"),Bench.SimulationStartS);
    Result->SetNumberField(TEXT("simulation_end_s"),GetWorld()->GetTimeSeconds());
    Result->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(TelemetryPath));
    Result->SetBoolField(TEXT("completed"),Completed);
    Result->SetStringField(TEXT("status"),Reason);
    // The history comparison requires identical conditions. Old setup files
    // still describe the same hardware, but old contact results are distinct.
    Conditions->SetStringField(TEXT("wheel_contact_model"),UCarMovement::ContactModelName());
    CastChecked<UCarMovement>(Movement())->WriteDamperConditions(*Conditions);
    Result->SetObjectField(TEXT("conditions"),Conditions);
    return Result;
}

void ACarPawn::FinishBench(bool Completed,const FString& Reason) {
    if(!bBenchRunning)return;
    if(Bench.bSkidpad){FinishSkidpadTest(Completed,Reason);return;}
    if(Bench.bBumpLane){FinishBumpTest(Completed,Reason);return;}
    bBenchRunning=false;
    SetControls(0,1,0);
    auto Result=CreateExperimentResult(TEXT("straight_bench_v1"),Completed,Reason,BenchProtocolConditions());
    auto Estimates=MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> ExpectedLoads;
    for(float Load:Bench.ExpectedLoadsN)ExpectedLoads.Add(MakeShared<FJsonValueNumber>(Load));
    Estimates->SetArrayField(TEXT("level_ground_corner_loads_n"),ExpectedLoads);
    Estimates->SetNumberField(TEXT("front_corner_frequency_hz"),Bench.FrontFrequencyHz);
    Estimates->SetNumberField(TEXT("rear_corner_frequency_hz"),Bench.RearFrequencyHz);
    Estimates->SetStringField(TEXT("assumptions"),TEXT("Small-angle rigid chassis on four linear springs; excludes bump stops, chassis contact and tire deflection. Frequencies are independent-corner estimates, not coupled body modes."));
    Result->SetObjectField(TEXT("estimates"),Estimates);
    auto Metrics=MakeShared<FJsonObject>();
    Metrics->SetBoolField(TEXT("target_speed_reached"),Bench.bReachedSpeed);
    Metrics->SetBoolField(TEXT("stopped"),Bench.bStopped);
    if(Bench.bReachedSpeed)Metrics->SetNumberField(TEXT("zero_to_40_kmh_s"),Bench.AccelerationS);
    else Metrics->SetField(TEXT("zero_to_40_kmh_s"),MakeShared<FJsonValueNull>());
    Metrics->SetNumberField(TEXT("brake_entry_speed_kmh"),Bench.BrakeEntryMps*3.6);
    if(Bench.bStopped) {
        Metrics->SetNumberField(TEXT("braking_distance_m"),Bench.BrakeDistanceM);
        Metrics->SetNumberField(TEXT("braking_time_s"),Bench.BrakeTimeS);
    } else {
        Metrics->SetField(TEXT("braking_distance_m"),MakeShared<FJsonValueNull>());
        Metrics->SetField(TEXT("braking_time_s"),MakeShared<FJsonValueNull>());
    }
    Metrics->SetNumberField(TEXT("bounce_peak_above_rest_cm"),Bench.BouncePeakCm);
    Metrics->SetNumberField(TEXT("bounce_peak_below_rest_cm"),-Bench.BounceMinCm);
    if(Bench.BounceRecoveryS>=0)Metrics->SetNumberField(TEXT("bounce_recovery_s"),Bench.BounceRecoveryS);
    else Metrics->SetField(TEXT("bounce_recovery_s"),MakeShared<FJsonValueNull>());
    TArray<TSharedPtr<FJsonValue>> Loads;
    double Sum=0;
    for(double Load:Bench.LoadIntegral){Sum+=Load;Loads.Add(MakeShared<FJsonValueNumber>(Load));}
    Metrics->SetArrayField(TEXT("static_corner_loads_n"),Loads);
    Metrics->SetNumberField(TEXT("static_total_load_n"),Sum);
    Metrics->SetNumberField(TEXT("measured_front_weight_fraction"),Sum>0?(Bench.LoadIntegral[0]+Bench.LoadIntegral[1])/Sum:0);
    Metrics->SetNumberField(TEXT("duration_s"),Bench.TotalTime);
    Result->SetObjectField(TEXT("metrics"),Metrics);
    BenchStatus=Reason;
    PersistExperimentResult(Result);
}

void ACarPawn::PersistExperimentResult(const TSharedRef<FJsonObject>& Result) {
    auto Timing=MakeShared<FJsonObject>();
    Timing->SetBoolField(TEXT("prior_fixed_game_tick"),bPriorFixedTimeStep);
    Timing->SetNumberField(TEXT("prior_fixed_delta_s"),PriorFixedDelta);
    Timing->SetNumberField(TEXT("prior_async_physics_step_s"),PriorPhysicsAsyncDelta);
    Timing->SetNumberField(TEXT("tick_count"),ExperimentTickCount);
    Timing->SetNumberField(TEXT("tick_min_s"),ExperimentTickCount?ExperimentMinDt:0);
    Timing->SetNumberField(TEXT("tick_max_s"),ExperimentMaxDt);
    Timing->SetNumberField(TEXT("wall_duration_s"),FPlatformTime::Seconds()-ExperimentWallStart);
    Timing->SetBoolField(TEXT("clock_restored"),false);
    Timing->SetBoolField(TEXT("physics_mode_restored"),false);
    if(ExperimentStudyHz){
        Timing->SetNumberField(TEXT("solver_observation_count"),ExperimentSolverSamples);
        Timing->SetNumberField(TEXT("solver_last_dt_min_s"),ExperimentSolverSamples?ExperimentSolverMinDt:0);
        Timing->SetNumberField(TEXT("solver_last_dt_max_s"),ExperimentSolverMaxDt);
        Timing->SetNumberField(TEXT("solver_time_advance_min_s"),ExperimentSolverSamples>1?ExperimentAdvanceMin:0);
        Timing->SetNumberField(TEXT("solver_time_advance_max_s"),ExperimentAdvanceMax);
    }
    Result->SetObjectField(TEXT("execution_timing"),Timing);
    RestoreExperimentClock(Result);
    LastBenchResult=Result;
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Experiments");
    IFileManager::Get().MakeDirectory(*Dir,true);
    BenchReportPath=FPaths::ConvertRelativePathToFull(Dir/(Result->GetStringField(TEXT("run_id"))+TEXT(".json")));
    FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Result,Writer);
    const bool Saved=FFileHelper::SaveStringToFile(Text,*BenchReportPath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    if(Saved){HistorySelectedId=Result->GetStringField(TEXT("run_id"));if(!bTestMode){RefreshBenchHistory();SaveBenchHistorySelection();}}
    FlushTelemetry();
    GarageMessage=Saved?(Result->GetBoolField(TEXT("completed"))?TEXT("Experiment saved to Saved/Experiments."):TEXT("Incomplete: ")+Result->GetStringField(TEXT("status"))):TEXT("Test finished, but the result file could not be saved.");
}

bool ACarPawn::ConfigureExperimentStepStudy(int32 Hz){
    if(!bTestMode||bBenchRunning||bExperimentClockActive||(Hz!=120&&Hz!=240&&Hz!=480))return false;
    ExperimentStudyHz=Hz;ExperimentStepSeconds=1./Hz;return true;
}

void ACarPawn::BeginExperimentClock(){
    check(!bExperimentClockActive);
    if(!bTestMode){ExperimentStudyHz=0;ExperimentStepSeconds=1./120.;}
    bPriorFixedTimeStep=FApp::UseFixedTimeStep();PriorFixedDelta=FApp::GetFixedDeltaTime();
    ExperimentWallStart=FPlatformTime::Seconds();ExperimentTickCount=0;ExperimentMinDt=1e6f;ExperimentMaxDt=0;
    ExperimentSolverSamples=0;ExperimentSolverMinDt=ExperimentAdvanceMin=1e6;ExperimentSolverMaxDt=ExperimentAdvanceMax=0;
    bExperimentClockActive=true;bExperimentClockReady=false;
    bExperimentClockApplied=false;
    ExperimentPhysicsWorld=GetWorld();
    PriorPhysicsAsyncDelta=GetWorld()->GetPhysicsScene()->GetSolver()->GetAsyncDeltaTime();
    // UE 5.8 actor tasks inherit a frame-time snapshot. Apply global clock
    // changes outside actor tasks, before the engine selects the next delta.
    ExperimentClockActivation=FCoreDelegates::OnBeginFrame.AddUObject(this,&ACarPawn::ActivateExperimentClock);
}

void ACarPawn::ActivateExperimentClock(){
    FCoreDelegates::OnBeginFrame.Remove(ExperimentClockActivation);ExperimentClockActivation.Reset();
    if(!bExperimentClockActive)return;
    bPriorFixedTimeStep=FApp::UseFixedTimeStep();PriorFixedDelta=FApp::GetFixedDeltaTime();
    auto* Solver=GetWorld()->GetPhysicsScene()->GetSolver();
    Solver->WaitOnPendingTasks_External();PriorPhysicsAsyncDelta=Solver->GetAsyncDeltaTime();Solver->DisableAsyncMode();
    FApp::SetFixedDeltaTime(ExperimentStepSeconds);FApp::SetUseFixedTimeStep(true);
    bExperimentClockApplied=true;
}

bool ACarPawn::CheckExperimentTick(float Delta){
    // Input and game-mode callbacks can start a test inside a frame whose delta
    // was already selected. Do not count that transition frame as test time.
    if(!bExperimentClockApplied){SetControls(0,0,0);return false;}
    const bool Fixed=FApp::UseFixedTimeStep()&&FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(),ExperimentStepSeconds,1.e-9)&&FMath::IsNearlyEqual(Delta,float(ExperimentStepSeconds),1.e-6f)&&!GetWorld()->GetPhysicsScene()->GetSolver()->IsUsingAsyncResults();
    if(!bExperimentClockReady&&!Fixed&&FApp::UseFixedTimeStep()&&FMath::IsNearlyEqual(FApp::GetFixedDeltaTime(),ExperimentStepSeconds,1.e-9)){bExperimentClockReady=true;SetControls(0,0,0);return false;}
    bExperimentClockReady=true;
    if(!Fixed){FinishBench(false,TEXT("Experiment clock changed during the test"));if(!bTestMode)OpenGarage();return false;}
    if(ExperimentStudyHz){
        // This actor ticks after physics. In synchronous mode the solver has
        // finished; verify its actual last dt and time advance, not just FApp.
        const auto* Solver=GetWorld()->GetPhysicsScene()->GetSolver();
        const double SolverDt=Solver->GetLastDt(),Time=Solver->GetSolverTime();
        const double Advance=Time-ExperimentPreviousSolverTime;
        if(FMath::Abs(SolverDt-ExperimentStepSeconds)>1.e-7||(ExperimentSolverSamples>0&&FMath::Abs(Advance-ExperimentStepSeconds)>1.e-7)){
            FinishBench(false,TEXT("Observed solver step differs from the numerical study"));return false;
        }
        ExperimentSolverMinDt=FMath::Min(ExperimentSolverMinDt,SolverDt);ExperimentSolverMaxDt=FMath::Max(ExperimentSolverMaxDt,SolverDt);
        if(ExperimentSolverSamples>0){ExperimentAdvanceMin=FMath::Min(ExperimentAdvanceMin,Advance);ExperimentAdvanceMax=FMath::Max(ExperimentAdvanceMax,Advance);}
        ++ExperimentSolverSamples;ExperimentPreviousSolverTime=Time;
    }
    ++ExperimentTickCount;ExperimentMinDt=FMath::Min(ExperimentMinDt,Delta);ExperimentMaxDt=FMath::Max(ExperimentMaxDt,Delta);
    return true;
}

void ACarPawn::RestoreExperimentClock(const TSharedPtr<FJsonObject>& Result){
    if(!bExperimentClockActive)return;
    FCoreDelegates::OnBeginFrame.Remove(ExperimentClockActivation);ExperimentClockActivation.Reset();
    bExperimentClockActive=false;
    if(!bExperimentClockApplied){if(Result.IsValid()){Result->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("clock_restored"),true);Result->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("physics_mode_restored"),true);}return;}
    const double PriorDelta=PriorFixedDelta;const bool PriorFixed=bPriorFixedTimeStep;
    const double PriorAsync=PriorPhysicsAsyncDelta;const TWeakObjectPtr<UWorld> PhysicsWorld=ExperimentPhysicsWorld;
    // Capture values, not the actor: EndPlay can request this after destruction.
    auto Handle=MakeShared<FDelegateHandle>();
    *Handle=FCoreDelegates::OnEndFrame.AddLambda([PriorDelta,PriorFixed,PriorAsync,PhysicsWorld,Result,Handle](){
        FApp::SetFixedDeltaTime(PriorDelta);FApp::SetUseFixedTimeStep(PriorFixed);
        bool PhysicsRestored=true;
        if(PhysicsWorld.IsValid()&&PhysicsWorld->GetPhysicsScene()){
            auto* Solver=PhysicsWorld->GetPhysicsScene()->GetSolver();Solver->WaitOnPendingTasks_External();Solver->SetAsyncDeltaTime(PriorAsync);PhysicsRestored=Solver->GetAsyncDeltaTime()==PriorAsync;
        }
        if(Result.IsValid()){
            Result->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("clock_restored"),FApp::UseFixedTimeStep()==PriorFixed&&FApp::GetFixedDeltaTime()==PriorDelta);
            Result->GetObjectField(TEXT("execution_timing"))->SetBoolField(TEXT("physics_mode_restored"),PhysicsRestored);
            const FString Path=FPaths::ProjectSavedDir()/TEXT("Experiments")/(Result->GetStringField(TEXT("run_id"))+TEXT(".json"));
            FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Result.ToSharedRef(),Writer);
            FFileHelper::SaveStringToFile(Text,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
        FCoreDelegates::OnEndFrame.Remove(*Handle);
    });
    bExperimentClockApplied=false;
}

void ACarPawn::AddExperimentClockConditions(const TSharedRef<FJsonObject>& Conditions) const{
    Conditions->SetBoolField(TEXT("fixed_game_tick"),FApp::UseFixedTimeStep());
    if(FApp::UseFixedTimeStep())Conditions->SetNumberField(TEXT("game_tick_s"),FApp::GetFixedDeltaTime());
    Conditions->SetNumberField(TEXT("async_physics_step_s"),UPhysicsSettings::Get()->AsyncFixedTimeStepSize);
    Conditions->SetStringField(TEXT("clock_policy"),bExperimentClockActive?(ExperimentStudyHz?TEXT("fixed_game_step_study_v1"):TEXT("fixed_game_120hz_v1")):TEXT("external_clock_v1"));
    if(bExperimentClockActive){
        Conditions->SetStringField(TEXT("physics_step_mode"),ExperimentStudyHz?TEXT("synchronous_step_study_v1"):TEXT("synchronous_120hz_v1"));
        Conditions->SetNumberField(TEXT("physics_step_s"),ExperimentStepSeconds);
        if(ExperimentStudyHz){
            Conditions->SetBoolField(TEXT("numerical_step_study"),true);Conditions->SetNumberField(TEXT("study_step_hz"),ExperimentStudyHz);
            Conditions->SetStringField(TEXT("physics_step_verification"),TEXT("solver_last_dt_and_time_advance_v1"));
        }
    }
}
