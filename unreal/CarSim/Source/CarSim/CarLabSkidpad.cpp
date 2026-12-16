#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "DrawDebugHelpers.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"
#include "CarSteeringMap.h"

bool ACarPawn::VerifySkidpadSurface(const TSharedPtr<FJsonObject>& C,FString& Reason) const{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SkidpadSurfaceAudit),false);Query.AddIgnoredActor(this);
    for(int32 I=0;I<128;++I)for(double Offset:{-C->GetNumberField(TEXT("surface_corridor_half_width_m")),0.,C->GetNumberField(TEXT("surface_corridor_half_width_m"))}){
        const double A=2*PI*I/128,R=C->GetNumberField(TEXT("radius_m"))+Offset;
        const FVector P((C->GetNumberField(TEXT("center_x_m"))+R*FMath::Cos(A))*100,(C->GetNumberField(TEXT("center_y_m"))+R*FMath::Sin(A))*100,C->GetNumberField(TEXT("surface_height_m"))*100);
        FHitResult Hit;
        if(!GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,200),P-FVector(0,0,50),ECC_WorldDynamic,Query)||FMath::Abs(Hit.ImpactPoint.Z-P.Z)>C->GetNumberField(TEXT("surface_tolerance_m"))*100){Reason=TEXT("Skidpad corridor is not clear flat paving. Check the saved facility.");return false;}
    }
    Reason=TEXT("384 simple-collision corridor heights verified.");return true;
}

void ACarPawn::StartSkidpadProtocol(int32 Direction){
    if(Direction!=1&&Direction!=-1){GarageMessage=TEXT("Skidpad turn sign must be +1 or -1.");return;}
    FString Text;TArray<uint8> Bytes;TSharedPtr<FJsonObject> C;
    const FString Path=FPaths::ProjectContentDir()/TEXT("Data/skidpad.json");
    if(!FFileHelper::LoadFileToString(Text,*Path)||!FFileHelper::LoadFileToArray(Bytes,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),C)||!C.IsValid()){GarageMessage=TEXT("Skidpad course data is missing.");return;}
    double Version=0;bool Valid=C->TryGetNumberField(TEXT("schema_version"),Version)&&Version==1;
    for(const TCHAR* Key:{TEXT("center_x_m"),TEXT("center_y_m"),TEXT("surface_height_m")}){double V=0;Valid&=C->TryGetNumberField(Key,V)&&FMath::IsFinite(V);}
    for(const TCHAR* Key:{TEXT("radius_m"),TEXT("target_speed_kmh"),TEXT("settle_duration_s"),TEXT("warmup_laps"),TEXT("measurement_laps"),TEXT("speed_error_limit_kmh"),TEXT("radial_error_limit_m"),TEXT("departure_limit_m"),TEXT("heading_error_limit_deg"),TEXT("speed_std_limit_kmh"),TEXT("lateral_accel_std_limit_m_s2"),TEXT("yaw_rate_std_limit_deg_s"),TEXT("roll_std_limit_deg"),TEXT("max_sample_interval_s"),TEXT("surface_tolerance_m"),TEXT("surface_corridor_half_width_m")}){double V=0;Valid&=C->TryGetNumberField(Key,V)&&FMath::IsFinite(V)&&V>0;}
    if(!Valid||C->GetNumberField(TEXT("radius_m"))<10||C->GetNumberField(TEXT("radius_m"))>40||C->GetNumberField(TEXT("target_speed_kmh"))>40||C->GetNumberField(TEXT("warmup_laps"))!=1||C->GetNumberField(TEXT("measurement_laps"))!=1||C->GetNumberField(TEXT("settle_duration_s"))<2||C->GetNumberField(TEXT("surface_corridor_half_width_m"))<C->GetNumberField(TEXT("radial_error_limit_m"))){GarageMessage=TEXT("Skidpad definition is unsupported or invalid.");return;}
    FString Reason;if(!VerifySkidpadSurface(C,Reason)){GarageMessage=Reason;return;}
    FString Pulse;
    if(bRacePadTest){
        FString Speed;
        FParse::Value(FCommandLine::Get(),TEXT("CarCircleKmh="),Speed);
        FParse::Value(FCommandLine::Get(),TEXT("CarCirclePulse="),Pulse);
        const int32 Kmh=FCString::Atoi(*Speed);
        if(!bRaceHill || Kmh<25 || Kmh>90 || Speed!=FString::FromInt(Kmh) ||
            (!Pulse.IsEmpty() && Pulse!=TEXT("coast") && Pulse!=TEXT("trail") && Pulse!=TEXT("power"))){
            GarageMessage=TEXT("Use the race car, CarCircleKmh=25..90 and optionally CarCirclePulse=coast, trail or power.");return;
        }
        C->SetNumberField(TEXT("target_speed_kmh"),Kmh);
    }
    CancelBench();BeginExperimentClock();DrivePad();
    ResetToTransform(FTransform(FRotator(0,Direction*90,0),FVector((C->GetNumberField(TEXT("center_x_m"))+C->GetNumberField(TEXT("radius_m")))*100,C->GetNumberField(TEXT("center_y_m"))*100,15)));
    Bench=FCarBenchState();Skidpad=FSkidpadRunState();Bench.bSkidpad=true;
    Skidpad.Pulse=Pulse;
    Bench.RunId=FGuid::NewGuid().ToString(EGuidFormats::Digits);Bench.Setup=SetupJson();Bench.SetupRevision=SetupRevision;Bench.SimulationStartS=GetWorld()->GetTimeSeconds();
    Skidpad.Direction=Direction;Skidpad.Config=C;Skidpad.ConfigDigest=FMD5::HashBytes(Bytes.GetData(),Bytes.Num());
    Skidpad.SamplePath=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Experiments")/(Bench.RunId+TEXT(".skidpad.csv")));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Skidpad.SamplePath),true);
    Skidpad.Samples=TEXT("simulation_time_s,protocol_time_s,dt_s,progress_rad,root_x_m,root_y_m,com_x_m,com_y_m,speed_kmh,com_vx_m_s,com_vy_m_s,yaw_deg,yaw_rate_rad_s,radial_error_m,heading_error_deg,steering_input,FL_steer_deg,FR_steer_deg,lateral_accel_right_m_s2,roll_deg,roll_excursion_deg,body_sideslip_deg,FL_spring_force_N,FR_spring_force_N,RL_spring_force_N,RR_spring_force_N,FL_contact,FR_contact,RL_contact,RR_contact,FL_tire_load_N,FR_tire_load_N,RL_tire_load_N,RR_tire_load_N\n");
    bBenchRunning=true;Movement()->SetHandbrakeInput(false);SetControls(0,0,0);BenchStatus=TEXT("Skidpad / settling on verified flat paving");
}

void ACarPawn::UpdateSkidpadTest(float Delta){
    auto& S=Skidpad;const auto C=S.Config;Bench.Time+=Delta;Bench.TotalTime+=Delta;
    const FVector P=GetActorLocation()/100,COM=GetMesh()->GetCenterOfMass()/100,V=GetMesh()->GetPhysicsLinearVelocity()/100;
    const FRotator Rotation=GetActorRotation();const double Speed=V.Size2D(),Target=C->GetNumberField(TEXT("target_speed_kmh"))/3.6,R=C->GetNumberField(TEXT("radius_m"));
    const double X=P.X-C->GetNumberField(TEXT("center_x_m")),Y=P.Y-C->GetNumberField(TEXT("center_y_m")),Angle=FMath::Atan2(Y,X),Radial=FMath::Sqrt(X*X+Y*Y)-R;
    const double Heading=FMath::FindDeltaAngleDegrees(Rotation.Yaw,FMath::RadiansToDegrees(Angle)+S.Direction*90);
    const double Yaw=FMath::DegreesToRadians(Rotation.Yaw),RightAccel=FVector::DotProduct((V-S.PreviousVelocity)/Delta,FVector(-FMath::Sin(Yaw),FMath::Cos(Yaw),0));S.PreviousVelocity=V;
    auto Finish=[&](bool Good,const FString& Why){FinishSkidpadTest(Good,Why);if(!bTestMode)OpenGarage();};
    if(P.ContainsNaN()||V.ContainsNaN()||!FMath::IsFinite(Angle)||!FMath::IsFinite(RightAccel)){Finish(false,TEXT("Nonfinite skidpad state"));return;}
    if(Bench.TotalTime>100){Finish(false,TEXT("Skidpad timed out before completing both laps and stopping"));return;}
    // A virtual reference line: no collision or saved facility changes.
    if(!bTestMode)for(int32 I=0;I<96;++I){
        auto Point=[&](int32 J){const double A=2*PI*J/96;return FVector((C->GetNumberField(TEXT("center_x_m"))+R*FMath::Cos(A))*100,(C->GetNumberField(TEXT("center_y_m"))+R*FMath::Sin(A))*100,4);};
        DrawDebugLine(GetWorld(),Point(I),Point(I+1),FColor(35,215,165),false,-1,0,2);
    }
    if(S.Phase==FSkidpadRunState::EPhase::Settle){
        SetControls(0,0,0);
        if(Bench.Time>=C->GetNumberField(TEXT("settle_duration_s"))-1){
            Bench.LoadTime+=Delta;S.RestRoll+=Rotation.Roll*Delta;
            for(int32 I=0;I<4;++I)Bench.LoadIntegral[I]+=Movement()->GetWheelState(I).SpringForce/100*Delta;
        }
        if(Bench.Time>=C->GetNumberField(TEXT("settle_duration_s"))){
            S.RestRoll/=Bench.LoadTime;double Total=0;for(double& Load:Bench.LoadIntegral){Load/=Bench.LoadTime;Total+=Load;}S.bStaticMeasured=true;
            if(FMath::Abs(Total/(VehicleMassKg*(-GetWorld()->GetGravityZ()/100))-1)>.07){Finish(false,TEXT("Static suspension support differs from vehicle weight"));return;}
            S.PreviousAngle=Angle;S.Phase=FSkidpadRunState::EPhase::Drive;Bench.Time=0;BenchStatus=TEXT("Skidpad / one warm-up lap under speed and path control");
            const auto Rest=CarWheelRestLayout(GetMesh(),*Movement(),S.SteeringLayoutCm);
            if(Rest.Num()!=4){Finish(false,TEXT("Skidpad controller requires four declared wheels"));return;}
            S.RearAxleXM=(Rest[2].X+Rest[3].X)/200;S.WheelbaseM=(Rest[0].X+Rest[1].X-Rest[2].X-Rest[3].X)/200;
            if(S.WheelbaseM<=0||S.SteeringLayoutCm.Y<=0||FMath::Abs(S.RearAxleXM)>=R){Finish(false,TEXT("Skidpad controller wheel layout is unsupported"));return;}
            S.SteeringMap=MakeShared<FCarSteeringMap>(Movement()->SteeringSetup,S.SteeringLayoutCm);
        }
        return;
    }
    const double Change=S.Direction*FMath::FindDeltaAngleRadians(S.PreviousAngle,Angle);S.PreviousAngle=Angle;
    if(FMath::Abs(Change)>.1||FMath::Abs(Radial)>C->GetNumberField(TEXT("departure_limit_m"))||FMath::Abs(Rotation.Roll)>30){Finish(false,TEXT("Skidpad departure, discontinuity or excessive body roll"));return;}
    // Hold the last steering *request* after the gated lap. The tires, steering
    // map, powertrain and assists still run normally during the transient.
    auto PulseControls=[&](){
        const float Fraction=FMath::Clamp(Bench.Time/.60f,0.f,1.f);
        SetControls(S.Pulse==TEXT("power") ? .85f : 0.f,
            S.Pulse==TEXT("trail") ? .60f*(1.f-Fraction) : 0.f,Steering);
    };
    if(S.Phase==FSkidpadRunState::EPhase::Pulse){
        if(Bench.Time>=.60f-1.e-6f)Finish(true,TEXT("Completed race circle and pedal transient"));
        else PulseControls();
        return;
    }
    if(S.Phase==FSkidpadRunState::EPhase::Drive){
        S.Progress+=Change;
        const double Start=2*PI*C->GetNumberField(TEXT("warmup_laps")),End=Start+2*PI*C->GetNumberField(TEXT("measurement_laps"));
        if(S.Progress>=Start&&S.Progress<=End){
            const double SteerL=Movement()->Wheels[0]->GetSteerAngle(),SteerR=Movement()->Wheels[1]->GetSteerAngle(),YawRate=GetMesh()->GetPhysicsAngularVelocityInRadians().Z;
            const double Roll=FMath::FindDeltaAngleDegrees(S.RestRoll,Rotation.Roll),Slip=FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(V,FVector(-FMath::Sin(Yaw),FMath::Cos(Yaw),0)),FVector::DotProduct(V,FVector(FMath::Cos(Yaw),FMath::Sin(Yaw),0))));
            const double Values[]={Speed*3.6,S.Direction*RightAccel,S.Direction*FMath::RadiansToDegrees(YawRate),S.Direction*(SteerL+SteerR)/2,Roll,S.Direction*Slip,Radial,Heading};
            const auto Outside=ReadCorner(S.Direction>0?0:1);
            if(Outside.Valid){
                S.OutsideFrontCompressionIntegral+=Outside.CompressionCm*Delta;
                S.OutsideFrontValidTime+=Delta;
            }
            S.Duration+=Delta;++S.Count;S.MinDt=FMath::Min(S.MinDt,double(Delta));S.MaxDt=FMath::Max(S.MaxDt,double(Delta));
            for(int32 I=0;I<8;++I){S.Sum[I]+=Values[I]*Delta;S.Square[I]+=Values[I]*Values[I]*Delta;}
            S.MaxSpeedError=FMath::Max(S.MaxSpeedError,FMath::Abs(Values[0]-Target*3.6));S.MaxRadialError=FMath::Max(S.MaxRadialError,FMath::Abs(Radial));S.MaxHeadingError=FMath::Max(S.MaxHeadingError,FMath::Abs(Heading));
            S.Samples+=FString::Printf(TEXT("%.6f,%.6f,%.9f,%.9f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.9f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f"),GetWorld()->GetTimeSeconds(),Bench.TotalTime,Delta,S.Progress,P.X,P.Y,COM.X,COM.Y,Speed*3.6,V.X,V.Y,Rotation.Yaw,YawRate,Radial,Heading,Steering,SteerL,SteerR,RightAccel,Rotation.Roll,Roll,Slip);
            for(int32 I=0;I<4;++I){const double Load=Movement()->GetWheelState(I).SpringForce/100;S.Samples+=FString::Printf(TEXT(",%.6f"),Load);}
            for(int32 I=0;I<4;++I){const bool Contact=Movement()->GetWheelState(I).bInContact;if(!Contact)S.ContactLoss[I]+=Delta;S.Samples+=Contact?TEXT(",1"):TEXT(",0");}
            for(int32 Wheel=0; Wheel<4; ++Wheel){
                const double TireLoad=ReadCorner(Wheel).LoadN;
                S.LoadIntegral[Wheel]+=TireLoad*Delta;
                S.Samples+=FString::Printf(TEXT(",%.6f"),TireLoad);
            }
            S.Samples+=TEXT("\n");
            BenchStatus=FString::Printf(TEXT("Skidpad / measuring lap / path %.2f m / speed %.2f km/h"),Radial,Speed*3.6);
        }
        // Pursuit curvature is defined at the rear axle. Adjust its reference
        // radius so the chassis-root circle remains the declared target.
        const double RearAxleX=S.RearAxleXM;
        const FVector Rear=GetActorTransform().TransformPosition(FVector(RearAxleX*100,0,0))/100;
        // Bounded integral feedback removes steady tire-slip/path bias. It
        // changes the driver's target only; measured errors still use R.
        if(Speed>2)S.PathRadiusCorrectionM=FMath::Clamp(S.PathRadiusCorrectionM+.35*Radial*Delta,-1.,1.);
        S.PathCorrectionMaxAbsM=FMath::Max(S.PathCorrectionMaxAbsM,FMath::Abs(S.PathRadiusCorrectionM));
        if(FMath::Abs(S.PathRadiusCorrectionM)>=.999999)S.PathCorrectionSaturatedS+=Delta;
        const double ControlledRadius=R-S.PathRadiusCorrectionM;
        const double RearRadius=FMath::Sqrt(ControlledRadius*ControlledRadius-RearAxleX*RearAxleX);
        const double RearAngle=FMath::Atan2(Rear.Y-C->GetNumberField(TEXT("center_y_m")),Rear.X-C->GetNumberField(TEXT("center_x_m")));
        const double LookAhead=FMath::Clamp(3+Speed*.25,3.,6.),TargetAngle=RearAngle+S.Direction*LookAhead/RearRadius;
        const FVector TargetWorld((C->GetNumberField(TEXT("center_x_m"))+RearRadius*FMath::Cos(TargetAngle))*100,(C->GetNumberField(TEXT("center_y_m"))+RearRadius*FMath::Sin(TargetAngle))*100,Rear.Z*100);
        const FVector Local=GetActorTransform().InverseTransformVector(TargetWorld-Rear*100)/100;
        const double WheelAngle=FMath::RadiansToDegrees(FMath::Atan2(2*S.WheelbaseM*Local.Y,FMath::Max(1.,Local.SizeSquared2D())));
        const double Command=S.SteeringMap->CommandForMeanAngle(WheelAngle,Movement()->GetForwardSpeed()/100,MaxSteeringDeg),Error=Target*FMath::Clamp(double(Bench.Time)/6.,0.,1.)-Speed;
        S.SpeedIntegral=FMath::Clamp(S.SpeedIntegral+Error*Delta*.08,-.2,.4);
        SetControls(FMath::Clamp(Error*.35+S.SpeedIntegral+.035,0.,.7),FMath::Clamp(-Error*.4,0.,.5),FMath::FInterpTo(Steering,float(Command),Delta,5));
        if(S.Progress>=End){
            S.bMeasuredLap=true;
            Bench.Time=0;
            if(bRacePadTest){
                if(S.Pulse.IsEmpty()){Finish(true,TEXT("Completed race circle"));return;}
                S.PulseStartS=GetWorld()->GetTimeSeconds();
                S.Phase=FSkidpadRunState::EPhase::Pulse;
                PulseControls();
                return;
            }
            S.Phase=FSkidpadRunState::EPhase::Brake;SetControls(0,1,Steering);BenchStatus=TEXT("Skidpad / measurement complete / braking to rest");
        }
        return;
    }
    SetControls(0,1,Steering);S.StableTime=Speed<.1?S.StableTime+Delta:0;
    if(S.StableTime>=.5){S.bStopped=true;Finish(true,TEXT("Completed"));}
    else if(Bench.Time>10)Finish(false,TEXT("Skidpad did not stop within 10 seconds"));
}

void ACarPawn::FinishSkidpadTest(bool Completed,const FString& Reason){
    if(!bBenchRunning)return;bBenchRunning=false;SetControls(0,1,0);auto& S=Skidpad;const auto C=S.Config;
    auto Mean=[&](int32 I){return S.Duration>0?S.Sum[I]/S.Duration:0.;};
    auto Std=[&](int32 I){return S.Duration>0?FMath::Sqrt(FMath::Max(0.,S.Square[I]/S.Duration-Mean(I)*Mean(I))):0.;};
    double Support=0;for(double Load:Bench.LoadIntegral)Support+=Load;
    const bool SupportValid=S.bStaticMeasured&&FMath::Abs(Support/(VehicleMassKg*(-GetWorld()->GetGravityZ()/100))-1)<=.07;
    // A full lap at 90 km/h lasts only 6.28 s on the 25 m pad.
    const bool Sampling=S.Count>(bRacePadTest?600:1000)&&S.MaxDt<=C->GetNumberField(TEXT("max_sample_interval_s"))+1.e-7&&S.bMeasuredLap;
    const bool Speed=S.MaxSpeedError<=C->GetNumberField(TEXT("speed_error_limit_kmh"));
    const bool Tracking=S.MaxRadialError<=C->GetNumberField(TEXT("radial_error_limit_m"))&&S.MaxHeadingError<=C->GetNumberField(TEXT("heading_error_limit_deg"));
    const bool Steady=Std(0)<=C->GetNumberField(TEXT("speed_std_limit_kmh"))&&Std(1)<=C->GetNumberField(TEXT("lateral_accel_std_limit_m_s2"))&&Std(2)<=C->GetNumberField(TEXT("yaw_rate_std_limit_deg_s"))&&Std(4)<=C->GetNumberField(TEXT("roll_std_limit_deg"));
    const bool Accepted=Completed&&SupportValid&&Sampling&&Speed&&Tracking&&Steady&&(bRacePadTest||S.bStopped);
    FString Status=Reason;if(Completed&&!Accepted)Status=TEXT("Skidpad sampling, support, speed, tracking or steady-state requirements failed");
    auto Conditions=MakeShared<FJsonObject>();Conditions->SetObjectField(TEXT("course"),C.ToSharedRef());Conditions->SetStringField(TEXT("course_digest_md5"),S.ConfigDigest);Conditions->SetNumberField(TEXT("turn_sign"),S.Direction);
    Conditions->SetStringField(TEXT("turn_direction"),S.Direction>0?TEXT("right_positive_steering"):TEXT("left_negative_steering"));Conditions->SetBoolField(TEXT("flat_corridor_verified"),true);
    Conditions->SetStringField(TEXT("surface_audit"),TEXT("384_simple_collision_world_dynamic_rays_v1"));Conditions->SetNumberField(TEXT("gravity_m_s2"),-GetWorld()->GetGravityZ()/100);
    Conditions->SetStringField(TEXT("speed_measurement"),TEXT("chassis COM horizontal world velocity magnitude"));
    Conditions->SetStringField(TEXT("acceleration_measurement"),TEXT("post-physics COM velocity finite difference projected on horizontal body-right; multiplied by turn sign for inward metrics"));
    Conditions->SetStringField(TEXT("path_reference"),TEXT("chassis root follows a virtual circle; not the older painted circle"));
    Conditions->SetStringField(TEXT("driver"),TEXT("rear_axle_pursuit_native_ackermann_bounded_radius_integral_v4"));
    auto Driver=MakeShared<FJsonObject>();Driver->SetNumberField(TEXT("wheelbase_m"),S.WheelbaseM);Driver->SetNumberField(TEXT("rear_axle_x_m"),S.RearAxleXM);Driver->SetNumberField(TEXT("native_steering_layout_x_cm"),S.SteeringLayoutCm.X);Driver->SetNumberField(TEXT("native_steering_layout_y_cm"),S.SteeringLayoutCm.Y);Driver->SetStringField(TEXT("rear_target_radius"),TEXT("sqrt((root_radius-radius_correction)^2-rear_axle_x_squared)"));Driver->SetStringField(TEXT("lookahead_m"),TEXT("clamp(3+0.25*horizontal_speed_m_s,3,6)"));Driver->SetNumberField(TEXT("steering_input_interpolation_rate"),5);Driver->SetNumberField(TEXT("inverse_bisection_iterations"),20);Driver->SetNumberField(TEXT("speed_ramp_s"),6);Driver->SetStringField(TEXT("steering_inverse"),TEXT("copy_of_native_setup_mean_front_roadwheel_angle_using_forward_speed_mph"));Driver->SetStringField(TEXT("speed_control"),TEXT("PI_0.35_0.08_feedforward_0.035_v1"));Driver->SetNumberField(TEXT("radius_correction_integral_gain_per_s"),.35);Driver->SetNumberField(TEXT("radius_correction_bound_m"),1);Driver->SetNumberField(TEXT("radius_correction_min_speed_m_s"),2);Driver->SetStringField(TEXT("radius_correction_update"),TEXT("clamp(previous+0.35*root_radial_error*dt,-1,1); zero at start; drive phase only"));Conditions->SetObjectField(TEXT("driver_parameters"),Driver);
    if(bRacePadTest){
        Conditions->RemoveField(TEXT("course_digest_md5"));
        Conditions->SetStringField(TEXT("base_course_digest_md5"),S.ConfigDigest);
        Conditions->SetStringField(TEXT("active_car"),SelectedCarName());
        Conditions->SetNumberField(TEXT("peak_torque_nm"),Movement()->EngineSetup.MaxTorque);
        Conditions->SetNumberField(TEXT("nominal_rear_share"),Movement()->DifferentialSetup.FrontRearSplit);
        Conditions->SetStringField(TEXT("post_lap_pedal"),S.Pulse);
        Conditions->SetNumberField(TEXT("post_lap_duration_s"),S.Pulse.IsEmpty()?0.:.60);
    }
    AddExperimentClockConditions(Conditions);auto Result=CreateExperimentResult(bRacePadTest?TEXT("race_circle_v1"):TEXT("skidpad_v1"),Accepted,Status,Conditions);auto M=MakeShared<FJsonObject>();
    if(S.PulseStartS>0)M->SetNumberField(TEXT("pulse_start_simulation_s"),S.PulseStartS);
    M->SetNumberField(TEXT("driver_radius_correction_final_m"),S.PathRadiusCorrectionM);M->SetNumberField(TEXT("driver_radius_correction_max_abs_m"),S.PathCorrectionMaxAbsM);M->SetNumberField(TEXT("driver_radius_correction_saturated_s"),S.PathCorrectionSaturatedS);
    M->SetBoolField(TEXT("static_support_valid"),SupportValid);M->SetBoolField(TEXT("sampling_valid"),Sampling);M->SetBoolField(TEXT("speed_valid"),Speed);M->SetBoolField(TEXT("tracking_valid"),Tracking);M->SetBoolField(TEXT("steady_state_valid"),Steady);M->SetBoolField(TEXT("measured_lap_completed"),S.bMeasuredLap);M->SetBoolField(TEXT("stopped"),S.bStopped);
    const TCHAR* Keys[]={TEXT("speed_mean_kmh"),TEXT("lateral_acceleration_inward_mean_m_s2"),TEXT("yaw_rate_inward_mean_deg_s"),TEXT("front_roadwheel_angle_inward_mean_deg"),TEXT("roll_excursion_mean_deg"),TEXT("body_sideslip_inward_mean_deg"),TEXT("radial_error_mean_m"),TEXT("heading_error_mean_deg")};
    const TCHAR* StdKeys[]={TEXT("speed_std_kmh"),TEXT("lateral_acceleration_std_m_s2"),TEXT("yaw_rate_std_deg_s"),TEXT("front_roadwheel_angle_std_deg"),TEXT("roll_std_deg"),TEXT("body_sideslip_std_deg"),TEXT("radial_error_std_m"),TEXT("heading_error_std_deg")};
    for(int32 I=0;I<8;++I){M->SetNumberField(Keys[I],Mean(I));M->SetNumberField(StdKeys[I],Std(I));}
    M->SetNumberField(TEXT("radial_error_rms_m"),S.Duration>0?FMath::Sqrt(S.Square[6]/S.Duration):0);M->SetNumberField(TEXT("radial_error_max_m"),S.MaxRadialError);M->SetNumberField(TEXT("heading_error_max_deg"),S.MaxHeadingError);M->SetNumberField(TEXT("speed_error_max_kmh"),S.MaxSpeedError);
    M->SetNumberField(TEXT("sample_count"),S.Count);M->SetNumberField(TEXT("measurement_duration_s"),S.Duration);M->SetNumberField(TEXT("sample_interval_min_s"),S.Count?S.MinDt:0);M->SetNumberField(TEXT("sample_interval_max_s"),S.MaxDt);M->SetNumberField(TEXT("progress_rad"),S.Progress);M->SetNumberField(TEXT("duration_s"),Bench.TotalTime);M->SetNumberField(TEXT("static_rest_roll_deg"),S.bStaticMeasured?S.RestRoll:0);
    TArray<TSharedPtr<FJsonValue>> Static,Dynamic,Loss;for(int32 I=0;I<4;++I){Static.Add(MakeShared<FJsonValueNumber>(S.bStaticMeasured?Bench.LoadIntegral[I]:0));Dynamic.Add(MakeShared<FJsonValueNumber>(S.Duration>0?S.LoadIntegral[I]/S.Duration:0));Loss.Add(MakeShared<FJsonValueNumber>(S.ContactLoss[I]));}
    if(S.Duration>0 && FMath::IsNearlyEqual(S.OutsideFrontValidTime,S.Duration,1.e-6))
        M->SetNumberField(TEXT("outside_front_compression_mean_cm"),S.OutsideFrontCompressionIntegral/S.Duration);
    M->SetArrayField(TEXT("static_corner_loads_n"),Static);M->SetNumberField(TEXT("static_total_load_n"),S.bStaticMeasured?Support:0);M->SetNumberField(TEXT("measured_front_weight_fraction"),Support>0?(Bench.LoadIntegral[0]+Bench.LoadIntegral[1])/Support:0);M->SetArrayField(TEXT("corner_load_mean_n"),Dynamic);M->SetArrayField(TEXT("corner_contact_loss_s"),Loss);
    Result->SetObjectField(TEXT("metrics"),M);Result->SetStringField(TEXT("samples_csv"),S.SamplePath);Result->SetNumberField(TEXT("sample_schema_version"),2);
    const bool Saved=FFileHelper::SaveStringToFile(S.Samples,*S.SamplePath,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);TArray<uint8> Bytes;
    if(Saved&&FFileHelper::LoadFileToArray(Bytes,*S.SamplePath))Result->SetStringField(TEXT("samples_digest_md5"),FMD5::HashBytes(Bytes.GetData(),Bytes.Num()));else{Result->SetBoolField(TEXT("completed"),false);Result->SetStringField(TEXT("status"),TEXT("Skidpad sample file could not be saved"));}
    Result->SetStringField(TEXT("limits"),bRacePadTest
        ? TEXT("One controlled lap after warmup. The first rejected target bounds this driver and setup only. Pedal transients are excluded from lap means. No stop phase.")
        : TEXT("One assumed rigid chassis with raycast tires and four direct springs. A controlled moderate-speed circle, not a maximum-grip, understeer-gradient or tire-calibration measurement. Driver tracking is gated separately; no real-car measurements or strength prediction."));
    BenchStatus=Status;PersistExperimentResult(Result);
}
