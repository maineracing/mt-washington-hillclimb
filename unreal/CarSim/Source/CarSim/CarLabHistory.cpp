#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace {
TSharedPtr<FJsonObject> ObjectField(const TSharedPtr<FJsonObject>& Object,const TCHAR* Key){
    const TSharedPtr<FJsonObject>* Value=nullptr;
    return Object.IsValid()&&Object->TryGetObjectField(Key,Value)&&Value->IsValid()?*Value:nullptr;
}
bool FiniteJson(const TSharedPtr<FJsonValue>& Value){
    if(!Value.IsValid())return false;
    if(Value->Type==EJson::Number)return FMath::IsFinite(Value->AsNumber());
    if(Value->Type==EJson::Array){for(const auto& V:Value->AsArray())if(!FiniteJson(V))return false;}
    if(Value->Type==EJson::Object){for(const auto& V:Value->AsObject()->Values)if(!FiniteJson(V.Value))return false;}
    return Value->Type!=EJson::None;
}
bool ReadObject(const FString& Path,TSharedPtr<FJsonObject>& Object){
    const int64 Size=IFileManager::Get().FileSize(*Path);
    if(Size<=0||Size>1024*1024)return false;
    FString Text;
    return FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Object)&&Object.IsValid();
}
FString PreferencesPath(){return FPaths::ProjectSavedDir()/TEXT("Garage/history.json");}
bool IsBatch(const TSharedPtr<FJsonObject>& Result){
    FString Origin;
    if(Result->TryGetStringField(TEXT("run_origin"),Origin))return Origin==TEXT("batch");
    // Older 0.3 records did not have an origin tag. Fixed-tick records were
    // produced by the native batch driver; variable-tick records stay visible.
    bool Fixed=false;ObjectField(Result,TEXT("conditions"))->TryGetBoolField(TEXT("fixed_game_tick"),Fixed);
    return Fixed;
}
}

bool ACarPawn::IsBenchResultValid(const TSharedPtr<FJsonObject>& Result){
    if(!Result.IsValid())return false;
    for(const auto& Field:Result->Values)if(!FiniteJson(Field.Value))return false;
    double Version=0;FString Protocol,Id,Created,Engine,Track;bool Completed=false;FGuid Guid;FDateTime Time;
    if(!Result->TryGetNumberField(TEXT("schema_version"),Version)||Version!=1||!Result->TryGetStringField(TEXT("protocol"),Protocol)||(Protocol!=TEXT("straight_bench_v1")&&Protocol!=TEXT("skidpad_v1")&&!IsBumpProtocol(Protocol))||!Result->TryGetStringField(TEXT("run_id"),Id)||!FGuid::ParseExact(Id,EGuidFormats::Digits,Guid)||!Result->TryGetStringField(TEXT("created_utc"),Created)||!FDateTime::ParseIso8601(*Created,Time)||!Result->TryGetStringField(TEXT("engine_version"),Engine)||Engine.IsEmpty()||!Result->TryGetStringField(TEXT("track_revision"),Track)||Track.IsEmpty()||!Result->TryGetBoolField(TEXT("completed"),Completed))return false;
    const auto Setup=ObjectField(Result,TEXT("setup")),Metrics=ObjectField(Result,TEXT("metrics")),Conditions=ObjectField(Result,TEXT("conditions"));
    if(!IsSetupJsonValid(Setup)||!Metrics.IsValid()||!Conditions.IsValid())return false;
    if(Protocol==TEXT("skidpad_v1")){
        bool Flag=false;double N=0;
        for(const TCHAR* Key:{TEXT("sampling_valid"),TEXT("speed_valid"),TEXT("tracking_valid"),TEXT("steady_state_valid"),TEXT("static_support_valid"),TEXT("measured_lap_completed"),TEXT("stopped")})if(!Metrics->TryGetBoolField(Key,Flag))return false;
        for(const TCHAR* Key:{TEXT("speed_mean_kmh"),TEXT("lateral_acceleration_inward_mean_m_s2"),TEXT("yaw_rate_inward_mean_deg_s"),TEXT("front_roadwheel_angle_inward_mean_deg"),TEXT("roll_excursion_mean_deg"),TEXT("body_sideslip_inward_mean_deg"),TEXT("radial_error_rms_m"),TEXT("sample_count"),TEXT("measurement_duration_s"),TEXT("speed_error_max_kmh"),TEXT("radial_error_max_m"),TEXT("heading_error_max_deg"),TEXT("static_total_load_n")})if(!Metrics->TryGetNumberField(Key,N))return false;
        const auto Course=ObjectField(Conditions,TEXT("course"));
        if(!Course.IsValid())return false;
        for(const TCHAR* Key:{TEXT("speed_error_limit_kmh"),TEXT("radial_error_limit_m"),TEXT("heading_error_limit_deg")})if(!Course->TryGetNumberField(Key,N)||N<=0)return false;
        return Course.IsValid()&&Conditions->TryGetNumberField(TEXT("turn_sign"),N)&&(N==1||N==-1);
    }
    if(IsBumpProtocol(Protocol)){
        bool Flag=false;
        for(const TCHAR* Key:{TEXT("sampling_valid"),TEXT("speed_valid"),TEXT("crossed_all_bumps")})if(!Metrics->TryGetBoolField(Key,Flag))return false;
        double Number=0;
        for(const TCHAR* Key:{TEXT("vertical_acceleration_filtered_peak_m_s2"),TEXT("vertical_acceleration_filtered_rms_m_s2"),TEXT("body_heave_peak_cm"),TEXT("pitch_excursion_peak_deg"),TEXT("corner_travel_range_max_cm"),TEXT("corner_contact_loss_max_s"),TEXT("speed_error_max_kmh"),TEXT("sample_count"),TEXT("measurement_duration_s")})if(!Metrics->TryGetNumberField(Key,Number)||Number<0)return false;
        const TArray<TSharedPtr<FJsonValue>>* Speeds=nullptr;
        if(!Metrics->TryGetArrayField(TEXT("nominal_front_axle_crossing_speeds_kmh"),Speeds)||Speeds->Num()!=3)return false;
        for(const auto& Speed:*Speeds)if(Speed->Type!=EJson::Number||Speed->AsNumber()<0)return false;
        return true;
    }
    bool Target=false,Stopped=false;
    if(!Metrics->TryGetBoolField(TEXT("target_speed_reached"),Target)||!Metrics->TryGetBoolField(TEXT("stopped"),Stopped))return false;
    const TArray<TSharedPtr<FJsonValue>>* Loads=nullptr;
    if(!Metrics->TryGetArrayField(TEXT("static_corner_loads_n"),Loads)||Loads->Num()!=4)return false;
    for(const auto& Load:*Loads)if(Load->Type!=EJson::Number||Load->AsNumber()<0)return false;
    for(const TCHAR* Key:{TEXT("zero_to_40_kmh_s"),TEXT("braking_distance_m"),TEXT("bounce_recovery_s"),TEXT("brake_entry_speed_kmh")}){
        const auto Value=Metrics->TryGetField(Key);
        if(!Value.IsValid()||(Value->Type!=EJson::Null&&(Value->Type!=EJson::Number||Value->AsNumber()<0)))return false;
    }
    double Value=0;
    if(!Metrics->TryGetNumberField(TEXT("brake_entry_speed_kmh"),Value))return false;
    if(Target&&(!Metrics->TryGetNumberField(TEXT("zero_to_40_kmh_s"),Value)||Value<=0))return false;
    if(Stopped&&!Metrics->TryGetNumberField(TEXT("braking_distance_m"),Value))return false;
    return true;
}

bool ACarPawn::AreBenchResultsComparable(const TSharedPtr<FJsonObject>& A,const TSharedPtr<FJsonObject>& B,FString& Reason){
    if(!IsBenchResultValid(A)||!IsBenchResultValid(B)){Reason=TEXT("Choose two valid results.");return false;}
    if(!A->GetBoolField(TEXT("completed"))||!B->GetBoolField(TEXT("completed"))){Reason=TEXT("An experiment was cancelled or incomplete.");return false;}
    const auto AM=A->GetObjectField(TEXT("metrics")),BM=B->GetObjectField(TEXT("metrics"));
    if(A->GetStringField(TEXT("protocol"))!=B->GetStringField(TEXT("protocol"))){Reason=TEXT("Different experiment protocols. Select matching run types.");return false;}
    for(const TCHAR* Key:{TEXT("track_revision"),TEXT("engine_version")})
        if(A->GetStringField(Key)!=B->GetStringField(Key)){Reason=TEXT("Protocol, track or engine versions differ.");return false;}
    const auto AS=A->GetObjectField(TEXT("setup")),BS=B->GetObjectField(TEXT("setup"));
    for(const TCHAR* Key:{TEXT("vehicle_geometry_revision"),TEXT("physics_model")})
        if(AS->GetStringField(Key)!=BS->GetStringField(Key)){Reason=TEXT("Geometry or physics model versions differ.");return false;}
    const auto AC=A->GetObjectField(TEXT("conditions")),BC=B->GetObjectField(TEXT("conditions"));
    const bool IsBump=IsBumpProtocol(A->GetStringField(TEXT("protocol")));
    const bool IsSkidpad=A->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1");
    for(const auto& Conditions:{AC,BC}){
        double Value=0;bool Fixed=false;FString Measurement;
        if(IsBump){
            FString Digest,Controller,Acceleration;
            if(!ObjectField(Conditions,TEXT("course")).IsValid()||!Conditions->TryGetStringField(TEXT("course_digest_md5"),Digest)||Digest.IsEmpty()||!Conditions->TryGetStringField(TEXT("speed_controller"),Controller)||Controller.IsEmpty()||!Conditions->TryGetStringField(TEXT("acceleration_measurement"),Acceleration)||Acceleration.IsEmpty()){Reason=TEXT("Bump course or measurement metadata is missing.");return false;}
        }
        if(IsSkidpad){
            FString Digest,Driver;bool Flat=false;
            if(!ObjectField(Conditions,TEXT("course")).IsValid()||!Conditions->TryGetStringField(TEXT("course_digest_md5"),Digest)||Digest.IsEmpty()||!Conditions->TryGetStringField(TEXT("driver"),Driver)||Driver.IsEmpty()||!Conditions->TryGetBoolField(TEXT("flat_corridor_verified"),Flat)||!Flat){Reason=TEXT("Skidpad course, driver or surface verification is missing.");return false;}
        }
        const TArray<const TCHAR*> Required=(IsBump||IsSkidpad)?TArray<const TCHAR*>{TEXT("gravity_m_s2"),TEXT("async_physics_step_s")}:TArray<const TCHAR*>{TEXT("target_speed_kmh"),TEXT("stop_threshold_m_s"),TEXT("bounce_release_cm"),TEXT("settle_duration_s"),TEXT("bounce_observation_s"),TEXT("bounce_height_tolerance_cm"),TEXT("bounce_vertical_speed_tolerance_cm_s"),TEXT("bounce_stable_hold_s"),TEXT("throttle_command"),TEXT("brake_command"),TEXT("lane_departure_limit_m"),TEXT("gravity_m_s2"),TEXT("async_physics_step_s")};
        for(const TCHAR* Key:Required)
            if(!Conditions->TryGetNumberField(Key,Value)||Value<=0){Reason=TEXT("Complete protocol metadata is required for deltas.");return false;}
        if(!Conditions->TryGetBoolField(TEXT("fixed_game_tick"),Fixed)||!Conditions->TryGetStringField(TEXT("speed_measurement"),Measurement)||Measurement.IsEmpty()||(Fixed&&(!Conditions->TryGetNumberField(TEXT("game_tick_s"),Value)||Value<=0))){Reason=TEXT("Control timing or speed-measurement metadata is missing.");return false;}
    }
    for(const auto& Result:{A,B}){
        const auto Conditions=Result->GetObjectField(TEXT("conditions"));bool Spatial=false;
        if(Conditions->TryGetBoolField(TEXT("spatial_collision_study"),Spatial)&&Spatial){
            const auto Course=ObjectField(Conditions,TEXT("course")),Execution=ObjectField(Result,TEXT("spatial_execution"));double N=0;bool Restored=false,Marked=false;FString Policy;
            if(!IsBump||!Course.IsValid()||!Course->TryGetNumberField(TEXT("collision_segments"),N)||(N!=32&&N!=64&&N!=128)||!Course->TryGetBoolField(TEXT("spatial_collision_study"),Marked)||!Marked||!Conditions->TryGetStringField(TEXT("spatial_policy"),Policy)||Policy!=TEXT("unsaved_mesh_substitution_same_course_v1")||!Execution.IsValid()||!Execution->TryGetBoolField(TEXT("production_meshes_restored"),Restored)||!Restored){Reason=TEXT("Spatial studies require supported, marked geometry and verified production-road restoration.");return false;}
        }
    }
    for(const auto& Result:{A,B}){
        const auto C=Result->GetObjectField(TEXT("conditions"));bool Phase=false;
        if(C->TryGetBoolField(TEXT("road_entry_phase_study"),Phase)&&Phase){
            const auto Course=ObjectField(C,TEXT("course")),Execution=ObjectField(Result,TEXT("spatial_execution"));double Q=-1,Shift=0,Hz=0,Speed=0,N=0;bool Marked=false,Locations=false,Spatial=false;FString Policy;
            if(!Course.IsValid()||!Execution.IsValid()||!C->TryGetBoolField(TEXT("spatial_collision_study"),Spatial)||!Spatial||!C->TryGetNumberField(TEXT("study_step_hz"),Hz)||(Hz!=120&&Hz!=240&&Hz!=480)||!C->TryGetStringField(TEXT("entry_phase_policy"),Policy)||Policy!=TEXT("nominal_quarter_step_bump_center_translation_v1")||!Course->TryGetBoolField(TEXT("road_entry_phase_study"),Marked)||!Marked||!Course->TryGetNumberField(TEXT("collision_segments"),N)||N!=64||!Course->TryGetNumberField(TEXT("road_entry_phase_quarter"),Q)||Q<0||Q>3||Q!=FMath::FloorToDouble(Q)||!Course->TryGetNumberField(TEXT("target_speed_kmh"),Speed)||!Course->TryGetNumberField(TEXT("road_entry_shift_m"),Shift)||!FMath::IsFinite(Shift)||FMath::Abs(Shift-Q*.25*Speed/3.6/Hz)>1.e-9||!Execution->TryGetBoolField(TEXT("production_locations_restored"),Locations)||!Locations){Reason=TEXT("Road-entry studies require supported shifts, fixed study timing and restored production locations.");return false;}
        }
    }
    if(AC->Values.Num()!=BC->Values.Num()){Reason=TEXT("Recorded protocol conditions differ.");return false;}
    for(const auto& Field:AC->Values){
        const auto Other=BC->TryGetField(Field.Key);
        if(!Other.IsValid()||!FJsonValue::CompareEqual(*Field.Value,*Other)){Reason=TEXT("Protocol conditions or control timing differ.");return false;}
    }
    if(IsBump&&!AC->GetBoolField(TEXT("fixed_game_tick"))){Reason=TEXT("Legacy variable-step bump results are for inspection. Run this setup again.");return false;}
    FString ClockPolicy;
    AC->TryGetStringField(TEXT("clock_policy"),ClockPolicy);
    if(IsSkidpad&&ClockPolicy!=TEXT("fixed_game_120hz_v1")){Reason=TEXT("Skidpad comparisons require the controlled 120 Hz protocol.");return false;}
    const bool Study=ClockPolicy==TEXT("fixed_game_step_study_v1");
    if((!ClockPolicy.IsEmpty()&&ClockPolicy!=TEXT("fixed_game_120hz_v1")&&ClockPolicy!=TEXT("external_clock_v1")&&!Study)||(!Study&&(AC->HasField(TEXT("numerical_step_study"))||AC->HasField(TEXT("study_step_hz"))))){Reason=TEXT("This timing policy is unsupported for comparison.");return false;}
    if(ClockPolicy==TEXT("fixed_game_120hz_v1")||Study){
        double Hz=120;bool StudyFlag=false;
        FString Verification;
        if(Study&&(!AC->TryGetBoolField(TEXT("numerical_step_study"),StudyFlag)||!StudyFlag||!AC->TryGetNumberField(TEXT("study_step_hz"),Hz)||(Hz!=120&&Hz!=240&&Hz!=480)||!AC->TryGetStringField(TEXT("physics_step_verification"),Verification)||Verification!=TEXT("solver_last_dt_and_time_advance_v1"))){Reason=TEXT("The numerical study step is unsupported or unverified.");return false;}
        const double Expected=1./Hz;const FString ExpectedMode=Study?TEXT("synchronous_step_study_v1"):TEXT("synchronous_120hz_v1");
        for(const auto& Run:{A,B}){
            const auto Conditions=Run->GetObjectField(TEXT("conditions")),Timing=ObjectField(Run,TEXT("execution_timing"));
            FString PhysicsMode;double Step=0,GameStep=0,Count=0,Min=0,Max=0;bool Fixed=false,ClockRestored=false,PhysicsRestored=false;
            if(!Timing.IsValid()||!Conditions->TryGetBoolField(TEXT("fixed_game_tick"),Fixed)||!Fixed||!Conditions->TryGetNumberField(TEXT("game_tick_s"),GameStep)||FMath::Abs(GameStep-Expected)>1.e-7||!Conditions->TryGetStringField(TEXT("physics_step_mode"),PhysicsMode)||PhysicsMode!=ExpectedMode||!Conditions->TryGetNumberField(TEXT("physics_step_s"),Step)||FMath::Abs(Step-Expected)>1.e-7||!Timing->TryGetBoolField(TEXT("clock_restored"),ClockRestored)||!ClockRestored||!Timing->TryGetBoolField(TEXT("physics_mode_restored"),PhysicsRestored)||!PhysicsRestored||!Timing->TryGetNumberField(TEXT("tick_count"),Count)||Count<=0||!Timing->TryGetNumberField(TEXT("tick_min_s"),Min)||!Timing->TryGetNumberField(TEXT("tick_max_s"),Max)||FMath::Abs(Min-Expected)>1.e-6||FMath::Abs(Max-Expected)>1.e-6){Reason=TEXT("Controlled timing or clock/physics restoration was not verified.");return false;}
            if(Study){
                double ObservedCount=0,PriorDelta=0;bool PriorFixed=false;
                if(!Timing->TryGetBoolField(TEXT("prior_fixed_game_tick"),PriorFixed)||!Timing->TryGetNumberField(TEXT("prior_fixed_delta_s"),PriorDelta)||PriorDelta<=0){Reason=TEXT("Study startup timing was not recorded.");return false;}
                if(!PriorFixed){Reason=TEXT("Variable-startup numerical studies are for inspection only.");return false;}
                if(!Timing->TryGetNumberField(TEXT("solver_observation_count"),ObservedCount)||ObservedCount<=1||ObservedCount!=Count){Reason=TEXT("Actual solver step observations are missing.");return false;}
                for(const TCHAR* Key:{TEXT("solver_last_dt_min_s"),TEXT("solver_last_dt_max_s"),TEXT("solver_time_advance_min_s"),TEXT("solver_time_advance_max_s")}){
                    double Observed=0;if(!Timing->TryGetNumberField(Key,Observed)||FMath::Abs(Observed-Expected)>1.e-7){Reason=TEXT("Actual solver steps differ from the study conditions.");return false;}
                }
            }
        }
        if(Study){
            const auto AT=A->GetObjectField(TEXT("execution_timing")),BT=B->GetObjectField(TEXT("execution_timing"));
            const bool AF=AT->GetBoolField(TEXT("prior_fixed_game_tick")),BF=BT->GetBoolField(TEXT("prior_fixed_game_tick"));
            if(AF!=BF||(AF&&FMath::Abs(AT->GetNumberField(TEXT("prior_fixed_delta_s"))-BT->GetNumberField(TEXT("prior_fixed_delta_s")))>1.e-9)){Reason=TEXT("Numerical study startup clocks differ.");return false;}
        }
    }
    if(IsBump){
        for(const auto& M:{AM,BM})for(const TCHAR* Key:{TEXT("sampling_valid"),TEXT("speed_valid"),TEXT("crossed_all_bumps")})if(!M->GetBoolField(Key)){Reason=TEXT("Both bump runs must meet sampling, speed and crossing requirements.");return false;}
        for(const auto& Run:{A,B}){
            const auto Values=Run->GetObjectField(TEXT("metrics"));double Weight=0,Gravity=0;
            if(!Values->TryGetNumberField(TEXT("static_total_load_n"),Weight)||!Run->GetObjectField(TEXT("conditions"))->TryGetNumberField(TEXT("gravity_m_s2"),Gravity)||FMath::Abs(Weight/(Run->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"))->GetNumberField(TEXT("mass_kg"))*Gravity)-1)>.07){Reason=TEXT("Static suspension support does not match the vehicle weight.");return false;}
        }
        const double AN=AM->GetNumberField(TEXT("sample_count")),BN=BM->GetNumberField(TEXT("sample_count"));
        if(AN<=0||BN<=0||FMath::Abs((AM->GetNumberField(TEXT("measurement_duration_s"))/AN)/(BM->GetNumberField(TEXT("measurement_duration_s"))/BN)-1)>.1){Reason=TEXT("Bump sampling cadences differ by more than 10 percent.");return false;}
        const auto& AV=AM->GetArrayField(TEXT("nominal_front_axle_crossing_speeds_kmh"));const auto& BV=BM->GetArrayField(TEXT("nominal_front_axle_crossing_speeds_kmh"));
        for(int I=0;I<3;++I)if(FMath::Abs(AV[I]->AsNumber()-BV[I]->AsNumber())>1){Reason=TEXT("Bump entry speeds differ by more than 1 km/h.");return false;}
    }else if(IsSkidpad){
        for(const auto& Run:{A,B}){
            const auto M=Run->GetObjectField(TEXT("metrics")),Course=Run->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"));
            for(const TCHAR* Key:{TEXT("sampling_valid"),TEXT("speed_valid"),TEXT("tracking_valid"),TEXT("steady_state_valid"),TEXT("static_support_valid"),TEXT("measured_lap_completed"),TEXT("stopped")})if(!M->GetBoolField(Key)){Reason=TEXT("Both skidpad runs must pass driver, sampling, support and steady-state gates.");return false;}
            const double Count=M->GetNumberField(TEXT("sample_count")),Duration=M->GetNumberField(TEXT("measurement_duration_s")),Gravity=Run->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("gravity_m_s2")),Mass=Run->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"))->GetNumberField(TEXT("mass_kg"));
            if(Count<=1000||FMath::Abs(Duration/Count-1./120)>1.e-7||FMath::Abs(M->GetNumberField(TEXT("static_total_load_n"))/(Mass*Gravity)-1)>.07||M->GetNumberField(TEXT("speed_error_max_kmh"))>Course->GetNumberField(TEXT("speed_error_limit_kmh"))||M->GetNumberField(TEXT("radial_error_max_m"))>Course->GetNumberField(TEXT("radial_error_limit_m"))||M->GetNumberField(TEXT("heading_error_max_deg"))>Course->GetNumberField(TEXT("heading_error_limit_deg"))){Reason=TEXT("Skidpad measurements do not meet the recorded quality limits.");return false;}
        }
        if(FMath::Abs(AM->GetNumberField(TEXT("speed_mean_kmh"))-BM->GetNumberField(TEXT("speed_mean_kmh")))>.5){Reason=TEXT("Skidpad mean speeds differ by more than 0.5 km/h.");return false;}
    }else{
        if(!AM->GetBoolField(TEXT("target_speed_reached"))||!BM->GetBoolField(TEXT("target_speed_reached"))||!AM->GetBoolField(TEXT("stopped"))||!BM->GetBoolField(TEXT("stopped"))){Reason=TEXT("Both runs must reach the target speed and stop.");return false;}
        if(FMath::Abs(AM->GetNumberField(TEXT("brake_entry_speed_kmh"))-BM->GetNumberField(TEXT("brake_entry_speed_kmh")))>.5){Reason=TEXT("Brake-entry speeds differ by more than 0.5 km/h.");return false;}
    }
    bool Fixed=false;AC->TryGetBoolField(TEXT("fixed_game_tick"),Fixed);
    Reason=Fixed?TEXT("Matching protocol and fixed control timing."):TEXT("Matching protocol; variable frame timing. Repeat runs before drawing conclusions.");
    return true;
}

TSharedPtr<FJsonObject> ACarPawn::SelectedBenchResult() const {
    return BenchHistory.IsValidIndex(BenchHistorySelection)?BenchHistory[BenchHistorySelection]:nullptr;
}

void ACarPawn::RefreshBenchHistory(const FString& Directory){
    if(!Directory.IsEmpty()){HistoryDirectory=Directory;bHistoryTransient=true;bHistoryPreferencesLoaded=false;}
    if(HistoryDirectory.IsEmpty())HistoryDirectory=FPaths::ProjectSavedDir()/TEXT("Experiments");
    if(!bHistoryPreferencesLoaded){
        TSharedPtr<FJsonObject> Preferences;
        const FString Path=bHistoryTransient?HistoryDirectory/TEXT("view_state.json"):PreferencesPath();
        if(ReadObject(Path,Preferences)){
            Preferences->TryGetStringField(TEXT("selected_run_id"),HistorySelectedId);
            Preferences->TryGetStringField(TEXT("reference_run_id"),HistoryReferenceId);
            Preferences->TryGetBoolField(TEXT("include_batch"),bHistoryIncludeBatch);
        }
        bHistoryPreferencesLoaded=true;
    }
    TArray<FString> Files;IFileManager::Get().FindFiles(Files,*(HistoryDirectory/TEXT("*.json")),true,false);
    TArray<TSharedPtr<FJsonObject>> Valid;TSet<FString> Seen;
    for(const FString& File:Files){
        TSharedPtr<FJsonObject> Result;
        if(!ReadObject(HistoryDirectory/File,Result)||!IsBenchResultValid(Result))continue;
        const FString Id=Result->GetStringField(TEXT("run_id"));
        if(!Seen.Contains(Id)){Seen.Add(Id);Valid.Add(Result);}
    }
    Valid.Sort([](const TSharedPtr<FJsonObject>& A,const TSharedPtr<FJsonObject>& B){
        FDateTime AT,BT;FDateTime::ParseIso8601(*A->GetStringField(TEXT("created_utc")),AT);FDateTime::ParseIso8601(*B->GetStringField(TEXT("created_utc")),BT);
        return AT==BT?A->GetStringField(TEXT("run_id"))>B->GetStringField(TEXT("run_id")):AT>BT;
    });
    BenchReference.Reset();BenchHistory.Reset();
    for(const auto& Result:Valid){
        if(Result->GetStringField(TEXT("run_id"))==HistoryReferenceId)BenchReference=Result;
        if(bHistoryIncludeBatch||!IsBatch(Result))BenchHistory.Add(Result);
    }
    BenchHistorySelection=0;
    for(int I=0;I<BenchHistory.Num();++I)if(BenchHistory[I]->GetStringField(TEXT("run_id"))==HistorySelectedId){BenchHistorySelection=I;break;}
    const auto Selected=SelectedBenchResult();
    if(!BenchReference.IsValid()&&Selected.IsValid())BenchReference=Selected;
    if(!LastBenchResult.IsValid()&&Selected.IsValid())LastBenchResult=Selected;
    if(Selected.IsValid())HistorySelectedId=Selected->GetStringField(TEXT("run_id"));
    if(BenchReference.IsValid())HistoryReferenceId=BenchReference->GetStringField(TEXT("run_id"));
    if(bTraceOpen)RefreshBenchTrace();
}

void ACarPawn::SaveBenchHistorySelection() const {
    if(bTestMode&&!bHistoryTransient)return;
    auto Object=MakeShared<FJsonObject>();Object->SetNumberField(TEXT("schema_version"),1);
    Object->SetStringField(TEXT("selected_run_id"),HistorySelectedId);
    Object->SetStringField(TEXT("reference_run_id"),HistoryReferenceId);
    Object->SetBoolField(TEXT("include_batch"),bHistoryIncludeBatch);
    FString Text;auto Writer=TJsonWriterFactory<>::Create(&Text);FJsonSerializer::Serialize(Object,Writer);
    const FString Path=bHistoryTransient?HistoryDirectory/TEXT("view_state.json"):PreferencesPath();
    const FString Temp=Path+TEXT(".tmp");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    if(FFileHelper::SaveStringToFile(Text,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))IFileManager::Get().Move(*Path,*Temp,true,true);
}
void ACarPawn::ToggleBenchHistory(){
    if(bHistoryOpen){bHistoryOpen=false;bTraceOpen=false;SaveBenchHistorySelection();return;}
    if(!bSetupOpen)OpenGarage();
    RefreshBenchHistory();bHistoryOpen=true;
}
void ACarPawn::SelectBenchHistory(int Direction){
    if(!bHistoryOpen||BenchHistory.IsEmpty())return;
    BenchHistorySelection=(BenchHistorySelection+Direction+BenchHistory.Num())%BenchHistory.Num();
    HistorySelectedId=SelectedBenchResult()->GetStringField(TEXT("run_id"));SaveBenchHistorySelection();
    if(bTraceOpen)RefreshBenchTrace();
}
void ACarPawn::PinBenchReference(){
    if(bBenchRunning||(!bHistoryOpen&&!bSetupOpen))return;
    const auto Result=bHistoryOpen?SelectedBenchResult():LastBenchResult;
    if(!IsBenchResultValid(Result)){GarageMessage=TEXT("Run an experiment before pinning a reference.");return;}
    BenchReference=Result;GarageMessage=TEXT("Pinned last result as A. Adjust setup, repeat the same test, then H to compare.");HistoryReferenceId=BenchReference->GetStringField(TEXT("run_id"));SaveBenchHistorySelection();
    if(bTraceOpen)RefreshBenchTrace();
}
void ACarPawn::ToggleBenchHistoryFilter(){
    if(!bHistoryOpen)return;
    bHistoryIncludeBatch=!bHistoryIncludeBatch;RefreshBenchHistory();SaveBenchHistorySelection();
}
void ACarPawn::LoadSelectedBenchSetup(){
    const auto Selected=SelectedBenchResult();if(!bHistoryOpen||!Selected.IsValid())return;
    const bool Loaded=LoadSetupJson(Selected->GetObjectField(TEXT("setup")));
    if(Loaded){bHistoryOpen=false;bTraceOpen=false;GarageMessage=TEXT("Recorded setup loaded. Saved setup slots are unchanged.");}
}
