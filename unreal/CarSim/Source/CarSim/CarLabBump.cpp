#include "CarLab.h"
#include "CarMovement.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "Serialization/JsonSerializer.h"

void ACarPawn::StartBumpTest(){StartBumpProtocol(false);}
void ACarPawn::StartSmoothBumpTest(){StartBumpProtocol(true);}
void ACarPawn::StartBumpProtocol(bool Smooth){
    const FString Path=FPaths::ProjectContentDir()/(Smooth?TEXT("Data/smooth_bump_lane.json"):TEXT("Data/bump_lane.json"));
    TArray<uint8> Bytes;FString Text;TSharedPtr<FJsonObject> Config;
    if(!FFileHelper::LoadFileToArray(Bytes,*Path)||!FFileHelper::LoadFileToString(Text,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Config)||!Config.IsValid()){
        GarageMessage=TEXT("Bump protocol data is missing. Rebuild the facility.");return;
    }
    double Version=0;const TArray<TSharedPtr<FJsonValue>>* Bumps=nullptr;
    bool Valid=Config->TryGetNumberField(TEXT("schema_version"),Version)&&Version==1;
    for(const TCHAR* Key:{TEXT("lane_center_y_m"),TEXT("start_x_m"),TEXT("measurement_start_x_m"),TEXT("measurement_end_x_m"),TEXT("brake_start_x_m"),TEXT("target_speed_kmh"),TEXT("settle_duration_s"),TEXT("lane_departure_limit_m"),TEXT("speed_error_limit_kmh"),TEXT("max_sample_interval_s"),TEXT("vertical_acceleration_filter_hz")}){
        double Value=0;Valid&=Config->TryGetNumberField(Key,Value)&&FMath::IsFinite(Value)&&Value>0;
    }
    Valid&=Config->TryGetArrayField(TEXT("bumps"),Bumps)&&Bumps->Num()==3;
    if(Valid){
        for(const auto& Value:*Bumps){
            if(Value->Type!=EJson::Object){Valid=false;break;}
            for(const TCHAR* Key:{TEXT("center_x_m"),TEXT("height_m"),TEXT("length_m"),TEXT("width_m")}){double N=0;Valid&=Value->AsObject()->TryGetNumberField(Key,N)&&FMath::IsFinite(N)&&N>0;}
        }
    }
    if(!Valid){GarageMessage=TEXT("Bump protocol data is invalid.");return;}
    FString Digest=FMD5::HashBytes(Bytes.GetData(),Bytes.Num());
    if(!LabTrack){TActorIterator<ACarLabTrack> It(GetWorld());if(It)LabTrack=*It;}
    if(!LabTrack||!(Smooth?LabTrack->SmoothLaneConfigDigest:LabTrack->BumpLaneConfigDigest).Equals(Digest,ESearchCase::IgnoreCase)){
        GarageMessage=TEXT("Bump geometry and protocol differ. Rebuild the facility map.");return;
    }
    // Production geometry is verified before any temporary study substitution.
    TSharedPtr<FJsonObject> GeometryAudit;
    if(Smooth){
        FString Reason;if(!VerifySmoothBumpGeometry(Config,Reason,&GeometryAudit)){GarageMessage=Reason;return;}
        if(SpatialStudySegments){
            if(!ApplySmoothSpatialStudy(Config,Digest,Reason)){GarageMessage=Reason;return;}
            if(!VerifySmoothBumpGeometry(Config,Reason,&GeometryAudit)){RestoreSmoothSpatialStudy();GarageMessage=Reason;return;}
            FString Variant;FJsonSerializer::Serialize(Config.ToSharedRef(),TJsonWriterFactory<>::Create(&Variant));
            FTCHARToUTF8 UTF8(*Variant);Digest=FMD5::HashBytes(reinterpret_cast<const uint8*>(UTF8.Get()),UTF8.Length());
        }
    }
    else for(int I=0;I<3;++I){
        const auto Obstacle=(*Bumps)[I]->AsObject();int32 Matches=0;
        const FName Tag(*FString::Printf(TEXT("VehicleLabBump_%d"),I));
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(Tag)){
            ++Matches;const auto* BumpMesh=It->GetStaticMeshComponent();
            const FVector Location(Obstacle->GetNumberField(TEXT("center_x_m"))*100,Config->GetNumberField(TEXT("lane_center_y_m"))*100,Obstacle->GetNumberField(TEXT("height_m"))*50);
            const FVector Scale(Obstacle->GetNumberField(TEXT("length_m")),Obstacle->GetNumberField(TEXT("width_m")),Obstacle->GetNumberField(TEXT("height_m")));
            if(!BumpMesh||!BumpMesh->GetStaticMesh()||BumpMesh->GetStaticMesh()->GetPathName()!=TEXT("/Engine/BasicShapes/Cube.Cube")||!BumpMesh->GetComponentLocation().Equals(Location,.01)||!BumpMesh->GetComponentScale().Equals(Scale,1.e-5)||!BumpMesh->GetComponentRotation().IsNearlyZero(.001)||BumpMesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision){GarageMessage=TEXT("Saved bump collision geometry differs from the protocol.");return;}
            // Probe the road at both tire centerlines on the Midnight rig's 185 cm track.
            FCollisionQueryParams Query(SCENE_QUERY_STAT(SharpBumpWheelPaths),false,this);
            const FCollisionResponseParams WheelResponses(Movement()->WheelTraceCollisionResponses);
            const double TopZ=Obstacle->GetNumberField(TEXT("height_m"))*100;
            for(const double WheelY:{-92.5,92.5}){
                const FVector Top(Location.X,Location.Y+WheelY,TopZ);
                FHitResult Hit;
                if(!GetWorld()->LineTraceSingleByChannel(Hit,Top+FVector(0,0,100),Top-FVector(0,0,100),ECC_WorldDynamic,Query,WheelResponses)
                    || Hit.GetComponent()!=BumpMesh || !FMath::IsNearlyEqual(Hit.ImpactPoint.Z,TopZ,.02)){
                    GarageMessage=TEXT("Wheel traces must hit each sharp bump at its specified height on both sides.");return;
                }
            }
        }
        if(Matches!=1){GarageMessage=TEXT("Bump obstacle references are missing or duplicated. Rebuild the map.");return;}
    }
    CancelBench();BeginExperimentClock();DrivePad();
    ResetToTransform(FTransform(FRotator::ZeroRotator,FVector(Config->GetNumberField(TEXT("start_x_m"))*100,Config->GetNumberField(TEXT("lane_center_y_m"))*100,15)));
    Bench=FCarBenchState();Bump=FBumpRunState();Bump.bSmooth=Smooth;
    Bench.bBumpLane=true;Bench.RunId=FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Bench.Setup=SetupJson();Bench.SetupRevision=SetupRevision;Bench.SimulationStartS=GetWorld()->GetTimeSeconds();
    Bump.Config=Config;Bump.ConfigDigest=Digest;Bump.GeometryAudit=GeometryAudit;
    Bump.SamplePath=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Experiments")/(Bench.RunId+TEXT(".samples.csv")));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Bump.SamplePath),true);
    Bump.Samples=TEXT("simulation_time_s,protocol_time_s,dt_s,x_m,speed_kmh,com_z_m,com_vz_m_s,vertical_a_raw_m_s2,vertical_a_filtered_m_s2,pitch_deg,roll_deg,FL_travel_cm,FR_travel_cm,RL_travel_cm,RR_travel_cm,FL_spring_force_N,FR_spring_force_N,RL_spring_force_N,RR_spring_force_N,FL_contact,FR_contact,RL_contact,RR_contact,FL_tire_load_N,FR_tire_load_N,RL_tire_load_N,RR_tire_load_N\n");
    bBenchRunning=true;Movement()->SetHandbrakeInput(false);SetControls(0,0,0);
    BenchStatus=TEXT("Bump lane / settling and measuring static height");
}

void ACarPawn::UpdateBumpTest(float Delta){
    Bench.Time+=Delta;Bench.TotalTime+=Delta;
    const auto C=Bump.Config;
    const FVector Position=GetActorLocation(),COM=GetMesh()->GetCenterOfMass(),Velocity=GetMesh()->GetPhysicsLinearVelocity()/100;
    if(Position.ContainsNaN()||COM.ContainsNaN()||Velocity.ContainsNaN()){
        FinishBumpTest(false,TEXT("Nonfinite vehicle state"));if(!bTestMode)OpenGarage();return;
    }
    const float Speed=Velocity.Size2D(),Target=C->GetNumberField(TEXT("target_speed_kmh"))/3.6;
    const float RawAcceleration=(Velocity.Z-Bump.PreviousVz)/FMath::Max(Delta,1.e-6f);
    Bump.PreviousVz=Velocity.Z;
    const float Alpha=1-FMath::Exp(-2*PI*C->GetNumberField(TEXT("vertical_acceleration_filter_hz"))*Delta);
    Bump.FilteredAcceleration+=Alpha*(RawAcceleration-Bump.FilteredAcceleration);
    const auto Return=[&](){if(!bTestMode)OpenGarage();};
    if(Bench.TotalTime>45){FinishBumpTest(false,TEXT("Bump protocol timed out"));Return();return;}
    if(Bump.Phase==FBumpRunState::EPhase::Settle){
        SetControls(0,0,0);
        if(Bench.Time>=C->GetNumberField(TEXT("settle_duration_s"))-1){
            Bench.LoadTime+=Delta;Bench.RestHeight+=COM.Z*Delta;
            Bump.RestPitch+=GetActorRotation().Pitch*Delta;Bump.RestRoll+=GetActorRotation().Roll*Delta;
            for(int I=0;I<4;++I)Bench.LoadIntegral[I]+=Movement()->GetWheelState(I).SpringForce/100*Delta;
        }
        if(Bench.Time>=C->GetNumberField(TEXT("settle_duration_s"))){
            Bench.RestHeight/=Bench.LoadTime;Bump.RestPitch/=Bench.LoadTime;Bump.RestRoll/=Bench.LoadTime;
            for(double& Load:Bench.LoadIntegral)Load/=Bench.LoadTime;
            Bump.bStaticMeasured=true;
            double Support=0;for(double Load:Bench.LoadIntegral)Support+=Load;
            if(FMath::Abs(Support/(VehicleMassKg*(-GetWorld()->GetGravityZ()/100))-1)>.07){FinishBumpTest(false,TEXT("Static suspension support differs from vehicle weight"));Return();return;}
            Bump.Phase=FBumpRunState::EPhase::Drive;Bench.Time=0;
            BenchStatus=TEXT("Bump lane / speed control to 30 km/h");
        }
        return;
    }
    if(Bump.Phase==FBumpRunState::EPhase::Drive){
        const float Error=Target-Speed;
        Bump.SpeedIntegral=FMath::Clamp(Bump.SpeedIntegral+Error*Delta*.08f,-.2f,.2f);
        SetControls(FMath::Clamp(Error*.35f+Bump.SpeedIntegral+.035f,0.f,.7f),FMath::Clamp(-Error*.4f,0.f,.5f),0);
        const float LaneError=FMath::Abs(Position.Y/100-C->GetNumberField(TEXT("lane_center_y_m")));
        Bump.MaxLaneErrorM=FMath::Max(Bump.MaxLaneErrorM,LaneError);
        if(LaneError>C->GetNumberField(TEXT("lane_departure_limit_m"))){FinishBumpTest(false,TEXT("Departed the bump test lane"));Return();return;}
        const auto& Bumps=C->GetArrayField(TEXT("bumps"));
        for(int I=0;I<3;++I){
            const auto Obstacle=Bumps[I]->AsObject();
            if(!Bump.Crossed[I]&&Position.X/100+1.36>=Obstacle->GetNumberField(TEXT("center_x_m"))-Obstacle->GetNumberField(TEXT("length_m"))/2){
                Bump.Crossed[I]=true;Bump.CrossingSpeedsKmh[I]=Speed*3.6;
            }
        }
        if(Position.X/100>=C->GetNumberField(TEXT("measurement_start_x_m"))&&Position.X/100<=C->GetNumberField(TEXT("measurement_end_x_m"))){
            Bump.WindowTime+=Delta;++Bump.SampleCount;
            Bump.MinSampleDt=FMath::Min(Bump.MinSampleDt,Delta);Bump.MaxSampleDt=FMath::Max(Bump.MaxSampleDt,Delta);
            Bump.MaxSpeedErrorKmh=FMath::Max(Bump.MaxSpeedErrorKmh,FMath::Abs(Error)*3.6f);
            Bump.SpeedErrorSquaredIntegral+=FMath::Square(Error*3.6f)*Delta;
            Bump.PeakRawAcceleration=FMath::Max(Bump.PeakRawAcceleration,FMath::Abs(RawAcceleration));
            Bump.PeakFilteredAcceleration=FMath::Max(Bump.PeakFilteredAcceleration,FMath::Abs(Bump.FilteredAcceleration));
            Bump.AccelerationSquaredIntegral+=FMath::Square(Bump.FilteredAcceleration)*Delta;
            Bump.PeakHeaveCm=FMath::Max(Bump.PeakHeaveCm,float(FMath::Abs(COM.Z-Bench.RestHeight)));
            Bump.PeakPitchDeg=FMath::Max(Bump.PeakPitchDeg,FMath::Abs(FMath::FindDeltaAngleDegrees(Bump.RestPitch,GetActorRotation().Pitch)));
            Bump.Samples+=FString::Printf(TEXT("%.6f,%.6f,%.9f,%.5f,%.5f,%.6f,%.6f,%.6f,%.6f,%.5f,%.5f"),GetWorld()->GetTimeSeconds(),Bench.TotalTime,Delta,Position.X/100,Speed*3.6,COM.Z/100,Velocity.Z,RawAcceleration,Bump.FilteredAcceleration,GetActorRotation().Pitch,GetActorRotation().Roll);
            for(int I=0;I<4;++I){float Travel=Movement()->GetSuspensionOffset(I);Bump.TravelMin[I]=FMath::Min(Bump.TravelMin[I],Travel);Bump.TravelMax[I]=FMath::Max(Bump.TravelMax[I],Travel);Bump.Samples+=FString::Printf(TEXT(",%.5f"),Travel);}
            for(int I=0;I<4;++I){float Load=Movement()->GetWheelState(I).SpringForce/100;Bump.PeakLoadN[I]=FMath::Max(Bump.PeakLoadN[I],Load);Bump.Samples+=FString::Printf(TEXT(",%.4f"),Load);}
            for(int I=0;I<4;++I){bool Contact=Movement()->GetWheelState(I).bInContact;if(!Contact)Bump.ContactLossS[I]+=Delta;Bump.Samples+=Contact?TEXT(",1"):TEXT(",0");}
            for(int32 Wheel=0; Wheel<4; ++Wheel)
                Bump.Samples+=FString::Printf(TEXT(",%.6f"),ReadCorner(Wheel).LoadN);
            Bump.Samples+=TEXT("\n");
            BenchStatus=TEXT("Bump lane / recording 25, 50 and 75 mm responses");
        }
        if(Position.X/100>=C->GetNumberField(TEXT("brake_start_x_m"))){Bump.Phase=FBumpRunState::EPhase::Brake;Bench.Time=0;SetControls(0,1,0);BenchStatus=TEXT("Bump lane / stopping after measurement");}
        return;
    }
    SetControls(0,1,0);Bump.StableTime=Speed<.1f?Bump.StableTime+Delta:0;
    if(Position.X/100>97){FinishBumpTest(false,TEXT("Insufficient stopping distance within the pad"));Return();return;}
    if(Bump.StableTime>=.5f||Bench.Time>10){FinishBumpTest(Bump.StableTime>=.5f,Bump.StableTime>=.5f?TEXT("Completed"):TEXT("Did not stop within 10 seconds"));Return();}
}

void ACarPawn::FinishBumpTest(bool Completed,const FString& Reason){
    if(!bBenchRunning)return;
    bBenchRunning=false;SetControls(0,1,0);
    if(!Bump.bStaticMeasured){Bench.LoadIntegral={0,0,0,0};Bench.RestHeight=0;Bump.RestPitch=0;}
    const bool SampleValid=Bump.SampleCount>100&&Bump.MaxSampleDt<=Bump.Config->GetNumberField(TEXT("max_sample_interval_s"))+1.e-6;
    const bool SpeedValid=Bump.MaxSpeedErrorKmh<=Bump.Config->GetNumberField(TEXT("speed_error_limit_kmh"));
    const bool CrossedAll=Bump.Crossed[0]&&Bump.Crossed[1]&&Bump.Crossed[2];
    double Support=0;for(double Load:Bench.LoadIntegral)Support+=Load;
    const bool SupportValid=Bump.bStaticMeasured&&FMath::Abs(Support/(VehicleMassKg*(-GetWorld()->GetGravityZ()/100))-1)<=.07;
    const bool Accepted=Completed&&SampleValid&&SpeedValid&&CrossedAll&&SupportValid;
    FString Status=Reason;
    if(Completed&&!SampleValid)Status=TEXT("Sampling did not meet the bump protocol");
    else if(Completed&&!SpeedValid)Status=TEXT("Speed control exceeded the bump protocol tolerance");
    else if(Completed&&!CrossedAll)Status=TEXT("Not all bump references were crossed");
    else if(Completed&&!SupportValid)Status=TEXT("Static suspension support differs from vehicle weight");
    auto Conditions=MakeShared<FJsonObject>();Conditions->SetObjectField(TEXT("course"),Bump.Config.ToSharedRef());
    Conditions->SetStringField(TEXT("course_digest_md5"),Bump.ConfigDigest);
    AddExperimentClockConditions(Conditions);
    Conditions->SetNumberField(TEXT("gravity_m_s2"),-GetWorld()->GetGravityZ()/100);
    Conditions->SetStringField(TEXT("speed_measurement"),TEXT("chassis horizontal world velocity magnitude"));
    Conditions->SetStringField(TEXT("acceleration_measurement"),TEXT("post-physics finite difference of COM vertical world velocity; first-order low-pass; kinematic acceleration, not specific force or seat acceleration"));
    Conditions->SetStringField(TEXT("speed_controller"),TEXT("PI_0.35_0.08_feedforward_0.035_v1"));
    if(Bump.bSmooth){Conditions->SetStringField(TEXT("road_collision"),TEXT("explicit_linear_convex_prisms_v1"));Conditions->SetBoolField(TEXT("road_geometry_verified"),true);}
    bool Spatial=false;Bump.Config->TryGetBoolField(TEXT("spatial_collision_study"),Spatial);
    if(Spatial){Conditions->SetBoolField(TEXT("spatial_collision_study"),true);Conditions->SetStringField(TEXT("spatial_policy"),TEXT("unsaved_mesh_substitution_same_course_v1"));}
    bool EntryPhase=false;Bump.Config->TryGetBoolField(TEXT("road_entry_phase_study"),EntryPhase);
    if(EntryPhase){Conditions->SetBoolField(TEXT("road_entry_phase_study"),true);Conditions->SetStringField(TEXT("entry_phase_policy"),TEXT("nominal_quarter_step_bump_center_translation_v1"));}
    auto Result=CreateExperimentResult(Bump.bSmooth?TEXT("smooth_bump_lane_v1"):TEXT("bump_lane_v1"),Accepted,Status,Conditions);
    Result->SetStringField(TEXT("samples_csv"),Bump.SamplePath);
    auto Metrics=MakeShared<FJsonObject>();Metrics->SetBoolField(TEXT("sampling_valid"),SampleValid);Metrics->SetBoolField(TEXT("speed_valid"),SpeedValid);Metrics->SetBoolField(TEXT("crossed_all_bumps"),CrossedAll);
    Metrics->SetBoolField(TEXT("static_support_valid"),SupportValid);
    Metrics->SetNumberField(TEXT("sample_count"),Bump.SampleCount);Metrics->SetNumberField(TEXT("measurement_duration_s"),Bump.WindowTime);
    Metrics->SetNumberField(TEXT("static_rest_com_z_m"),Bench.RestHeight/100);Metrics->SetNumberField(TEXT("static_rest_pitch_deg"),Bump.RestPitch);
    Metrics->SetNumberField(TEXT("sample_interval_min_s"),Bump.SampleCount?Bump.MinSampleDt:0);Metrics->SetNumberField(TEXT("sample_interval_max_s"),Bump.MaxSampleDt);
    Metrics->SetNumberField(TEXT("vertical_acceleration_raw_peak_m_s2"),Bump.PeakRawAcceleration);
    Metrics->SetNumberField(TEXT("vertical_acceleration_filtered_peak_m_s2"),Bump.PeakFilteredAcceleration);
    Metrics->SetNumberField(TEXT("vertical_acceleration_filtered_rms_m_s2"),Bump.WindowTime>0?FMath::Sqrt(Bump.AccelerationSquaredIntegral/Bump.WindowTime):0);
    Metrics->SetNumberField(TEXT("body_heave_peak_cm"),Bump.PeakHeaveCm);Metrics->SetNumberField(TEXT("pitch_excursion_peak_deg"),Bump.PeakPitchDeg);
    Metrics->SetNumberField(TEXT("speed_error_max_kmh"),Bump.MaxSpeedErrorKmh);Metrics->SetNumberField(TEXT("speed_error_rms_kmh"),Bump.WindowTime>0?FMath::Sqrt(Bump.SpeedErrorSquaredIntegral/Bump.WindowTime):0);
    Metrics->SetNumberField(TEXT("lane_error_max_m"),Bump.MaxLaneErrorM);
    auto Array=[](const TArray<float>& Values){TArray<TSharedPtr<FJsonValue>> Out;for(float V:Values)Out.Add(MakeShared<FJsonValueNumber>(V));return Out;};
    TArray<float> Ranges;for(int I=0;I<4;++I)Ranges.Add(Bump.SampleCount?Bump.TravelMax[I]-Bump.TravelMin[I]:0);
    Metrics->SetArrayField(TEXT("corner_travel_range_cm"),Array(Ranges));Metrics->SetArrayField(TEXT("corner_contact_loss_s"),Array(Bump.ContactLossS));Metrics->SetArrayField(TEXT("corner_suspension_force_peak_n"),Array(Bump.PeakLoadN));
    Metrics->SetArrayField(TEXT("nominal_front_axle_crossing_speeds_kmh"),Array(Bump.CrossingSpeedsKmh));
    Metrics->SetNumberField(TEXT("corner_travel_range_max_cm"),FMath::Max(FMath::Max(Ranges[0],Ranges[1]),FMath::Max(Ranges[2],Ranges[3])));
    Metrics->SetNumberField(TEXT("corner_contact_loss_max_s"),FMath::Max(FMath::Max(Bump.ContactLossS[0],Bump.ContactLossS[1]),FMath::Max(Bump.ContactLossS[2],Bump.ContactLossS[3])));
    Metrics->SetNumberField(TEXT("duration_s"),Bench.TotalTime);
    TArray<TSharedPtr<FJsonValue>> Loads;double Total=0;for(double V:Bench.LoadIntegral){Total+=V;Loads.Add(MakeShared<FJsonValueNumber>(V));}Metrics->SetArrayField(TEXT("static_corner_loads_n"),Loads);
    Metrics->SetNumberField(TEXT("static_total_load_n"),Total);Metrics->SetNumberField(TEXT("measured_front_weight_fraction"),Total>0?(Bench.LoadIntegral[0]+Bench.LoadIntegral[1])/Total:0);
    Result->SetObjectField(TEXT("metrics"),Metrics);
    const FString Contact=UCarMovement::ContactModel()==UCarMovement::EContactModel::Rolling
        ? TEXT("sampled circular tread profiles") : TEXT("single-point wheel traces");
    const FString Road=Bump.bSmooth ? TEXT("a piecewise-linear raised-cosine road") : TEXT("sharp rectangular obstacles");
    Result->SetStringField(TEXT("limits"),TEXT("Rigid chassis with ")+Contact+TEXT(" over ")+Road+
        TEXT(". No tire carcass deflection, separate unsprung bodies, calibrated bump stops or seat/occupant model."));
    if(!FFileHelper::SaveStringToFile(Bump.Samples,*Bump.SamplePath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){Result->SetBoolField(TEXT("completed"),false);Result->SetStringField(TEXT("status"),TEXT("Could not save bump sample data"));}
    else {
        TArray<uint8> SavedBytes;
        if(FFileHelper::LoadFileToArray(SavedBytes,*Bump.SamplePath)){Result->SetNumberField(TEXT("sample_schema_version"),2);Result->SetStringField(TEXT("samples_digest_md5"),FMD5::HashBytes(SavedBytes.GetData(),SavedBytes.Num()));}
        else {Result->SetBoolField(TEXT("completed"),false);Result->SetStringField(TEXT("status"),TEXT("Could not verify saved bump samples"));}
    }
    if(Bump.GeometryAudit.IsValid())Result->SetObjectField(TEXT("road_geometry_audit"),Bump.GeometryAudit);
    if(Spatial){
        RestoreSmoothSpatialStudy();auto Execution=MakeShared<FJsonObject>();Execution->SetBoolField(TEXT("production_meshes_restored"),IsSmoothSpatialStudyRestored());Execution->SetBoolField(TEXT("production_locations_restored"),IsSmoothSpatialStudyRestored());Execution->SetStringField(TEXT("saved_map"),TEXT("never_written"));Result->SetObjectField(TEXT("spatial_execution"),Execution);
        if(!IsSmoothSpatialStudyRestored()){Result->SetBoolField(TEXT("completed"),false);Result->SetStringField(TEXT("status"),TEXT("Production road geometry was not restored"));}
    }
    BenchStatus=Status;PersistExperimentResult(Result);
}
