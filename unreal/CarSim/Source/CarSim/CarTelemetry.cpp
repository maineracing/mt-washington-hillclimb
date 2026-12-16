#include "CarLab.h"
#include "CarDirtGround.h"
#include "CarMovement.h"
#include "CarPhysicsLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif

void FCarPhysicsLog::Drain(ACarPawn& Car,bool Flush)
{
    if(Car.TelemetryPath.IsEmpty() || (Samples.IsEmpty() && Buffer.IsEmpty()))return;
    const FString Path=Car.TelemetryPath+TEXT(".physics.csv");
    if(!HasLast && !IFileManager::Get().FileExists(*Path)) {
        Buffer=TEXT("time_s,dt_s,step,dropped,setup_revision,venue,lap,recoveries,marker,x_m,y_m,z_m,vx_m_s,vy_m_s,vz_m_s,speed_m_s,roll_deg,pitch_deg,yaw_deg,roll_rate_deg_s,pitch_rate_deg_s,yaw_rate_deg_s,body_slip_deg,long_g,lat_g,vertical_g,throttle,brake,steer,handbrake,lever_level,road_steer_deg,gear,rpm,engine_torque_Nm,turbo_spool,coupling,rear_disconnect");
        for(const TCHAR* W:{TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")})
            for(const TCHAR* Channel:{TEXT("wheel_m_s"),TEXT("road_m_s"),TEXT("side_m_s"),TEXT("slip_ratio"),TEXT("slip_deg"),
                TEXT("compression_cm"),TEXT("damper_m_s"),TEXT("tire_load_N"),TEXT("fx_N"),TEXT("fy_N"),TEXT("limit_N"),
                TEXT("brake_Nm"),TEXT("drive_Nm"),TEXT("steer_deg"),TEXT("material_mu"),TEXT("contact"),TEXT("abs"),
                TEXT("clipped"),TEXT("surface")})
                Buffer.Appendf(TEXT(",%s_%s"),W,Channel);
        for(const TCHAR* W:{TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")})
            Buffer.Appendf(TEXT(",%s_road_grip,%s_wear_mm"),W,W);
        for(const TCHAR* W:{TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")})
            Buffer.Appendf(TEXT(",%s_trace_hit,%s_trace_compression_cm"),W,W);
        Buffer+=TEXT(",FL_pre_bar_N,FR_pre_bar_N");
        Buffer+=TEXT("\n");
    }
    FSample S;
    while(Samples.Dequeue(S)) {
        const double Interval=S.Time-Last.Time;
        const bool Continuous=HasLast && S.Step==Last.Step+1 && Interval>1.e-6 && Interval<=.25 &&
            FVector::Dist(S.Position,Last.Position)<3.+Interval*FMath::Max(S.Velocity.Size(),Last.Velocity.Size());
        const FQuat Q=S.Attitude.Quaternion();
        const FVector Body=Q.UnrotateVector(S.Velocity);
        const FVector Rate=Q.UnrotateVector(S.AngularDeg);
        Buffer.Appendf(TEXT("%.7f,%.7f,%llu,%u,%d,%s,%d,%d,%d,%.4f,%.4f,%.4f,%.5f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,"),
            S.Time,S.Dt,S.Step,Dropped.Load(),Revision,Venue,Lap,Recoveries,S.Marker,
            S.Position.X,S.Position.Y,S.Position.Z,S.Velocity.X,S.Velocity.Y,S.Velocity.Z,Body.X,
            S.Attitude.Roll,S.Attitude.Pitch,S.Attitude.Yaw,Rate.X,Rate.Y,S.AngularDeg.Z);
        if(Body.X>1.)Buffer.Appendf(TEXT("%.4f"),FMath::RadiansToDegrees(FMath::Atan2(Body.Y,Body.X)));
        if(Continuous) {
            const FVector G=Q.UnrotateVector(S.Velocity-Last.Velocity)/(Interval*9.80665);
            Buffer.Appendf(TEXT(",%.5f,%.5f,%.5f"),G.X,G.Y,G.Z);
        } else Buffer+=TEXT(",,,");
        Buffer.Appendf(TEXT(",%.4f,%.4f,%.4f,%.4f,%d,%.4f,%d,%.1f,%.2f,"),
            S.Throttle,S.Brake,S.Steer,S.Lever,S.LeverLevel,.5f*(S.Wheels[0].SteerDeg+S.Wheels[1].SteerDeg),S.Gear,S.Rpm,S.Torque);
        if(Race)Buffer.Appendf(TEXT("%.4f,%.4f"),S.Boost,S.Coupling);
        else Buffer+=TEXT(",");
        Buffer.Appendf(TEXT(",%.4f"),S.Disconnect);
        for(int I=0;I<4;++I) {
            const auto& W=S.Wheels[I];
            Buffer.Appendf(TEXT(",%.4f,"),W.Tread);
            if(W.Contact) {
                Buffer.Appendf(TEXT("%.4f,%.4f,"),W.Road,W.Side);
                if(FMath::Abs(W.Road)>2.5f)Buffer.Appendf(TEXT("%.4f"),(W.Tread-W.Road)/W.Road);
                Buffer.Appendf(TEXT(",%.4f"),W.SlipDeg);
            } else Buffer+=TEXT(",,,");
            Buffer.Appendf(TEXT(",%.4f,"),W.TravelCm);
            if(Continuous && W.Contact && Last.Wheels[I].Contact)
                Buffer.Appendf(TEXT("%.5f"),(W.TravelCm-Last.Wheels[I].TravelCm)*.01/Interval);
            Buffer.Appendf(TEXT(",%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,"),W.LoadN,W.Fx,W.Fy,W.LimitN,W.BrakeNm,W.DriveNm,W.SteerDeg);
            if(W.Contact)Buffer.Appendf(TEXT("%.4f"),W.Mu);
            Buffer.Appendf(TEXT(",%d,%d,%d,%s"),int32(W.Contact),int32(W.ABS),int32(W.Clipped),W.Surface);
        }
        for(const auto& W:S.Wheels){
            if(W.RoadGrip>0.f)Buffer.Appendf(TEXT(",%.4f,%.3f"),W.RoadGrip,W.WearMm);
            else Buffer+=TEXT(",,");
        }
        for(const auto& W:S.Wheels){
            Buffer.Appendf(TEXT(",%d,"),int32(W.TraceHit));
            if(W.TraceHit)Buffer.Appendf(TEXT("%.4f"),W.TraceTravelCm);
        }
        for(int I=0;I<2;++I){
            Buffer+=TEXT(",");
            if(S.Wheels[I].PreBarN>=0.f)Buffer.Appendf(TEXT("%.3f"),S.Wheels[I].PreBarN);
        }
        Buffer+=TEXT("\n");
        Last=S;
        HasLast=true;
    }
    if((Flush || Buffer.Len()>=128*1024) && !Buffer.IsEmpty()) {
        if(!FFileHelper::SaveStringToFile(Buffer,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
            &IFileManager::Get(),FILEWRITE_Append))Car.bLogWriteFailed=true;
        Buffer.Reset();
    }
}

const TCHAR* ACarPawn::TelemetryVenue() const
{
    if(bSetupOpen)return TEXT("garage");
    if(HillCourse)return HillCourse->IsRallyStage()?TEXT("rally_stage"):TEXT("hill");
    if(bDirtPad)return OnSnow()?TEXT("winter_pad"):TEXT("summer_pad");
    if(OnRally())return TEXT("mini_rally");
    return bOnCircuit?TEXT("circuit"):TEXT("dynamics_pad");
}

void ACarPawn::StartTelemetry()
{
    // Append to the legacy schema, including its original column order.
    Telemetry.RemoveFromEnd(TEXT("\n"));
    Telemetry+=TEXT(",venue,dt_s,distance_m,marker,handbrake,lever_level,road_steer_deg,yaw_rate_deg_s,body_slip_deg,long_g,lat_g,vertical_g,lap_s,route_m,physics_step");
    for(const TCHAR* Corner:{TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")})
        for(const TCHAR* Field:{TEXT("wheel_m_s"),TEXT("slip_ratio"),TEXT("slip_deg"),TEXT("compression_cm"),TEXT("surface")})
            Telemetry.Appendf(TEXT(",%s_%s"),Corner,Field);
    Telemetry+=TEXT(",ffb_source,ffb_turn,ffb_front_use,ffb_rear_slip_deg,ffb_grip,ffb_counter,ffb_rut_mm,ffb_groove,ffb_impact,ffb_road,ffb_limit_pct,ffb_command,ffb_motor_request,ffb_api_ok\n");
    bLogEveryFrame=FParse::Param(FCommandLine::Get(),TEXT("CarLogEveryFrame"));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Telemetry");
    IFileManager::Get().MakeDirectory(*Dir,true);
    TelemetryPath=Dir/(FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))+
        FString::Printf(TEXT("_%u.csv"),FPlatformProcess::GetCurrentProcessId()));
}

static const TCHAR* LogSurface(const ACarPawn& Car,const FWheelStatus& W)
{
    if(!W.bIsValid)return TEXT("unknown");
    if(!W.bInContact)return TEXT("air");
    if(Car.bDirtPad) {
        const bool Pool=DirtGround::Wetness(W.ContactPoint)>.5f;
        if(Car.OnSnow())return Pool?TEXT("ice"):TEXT("snow");
        if(Pool)return TEXT("water");
    }
    if(!W.PhysMaterial.IsValid())return TEXT("unknown");
    static const FName Gravel(TEXT("PM_LooseGravel")),Soil(TEXT("PM_OffRoad"));
    const FName Material=W.PhysMaterial->GetFName();
    if(Material==Gravel)return TEXT("gravel");
    if(Material==Soil)return TEXT("soil");
    return TEXT("paved");
}

void ACarPawn::AppendDrivingChannels()
{
    auto* M=CastChecked<UCarMovement>(Movement());
    const double Now=GetWorld()->GetTimeSeconds();
    const double Dt=Now-LogLastTime;
    const FVector Position=GetActorLocation()*.01;
    const FVector Velocity=GetMesh()->GetPhysicsLinearVelocity()*.01;
    const auto Pose=GetActorQuat();
    const FVector Local=Pose.UnrotateVector(Velocity);
    // Differentiate world COM velocity before rotating it into body axes.
    // Do not manufacture accelerations across restarts, rejoins or long stalls.
    const bool Continuous=LogLastTime>=0. && Dt>1.e-5 && Dt<=.25 &&
        FVector::Dist(Position,LogPosition)<3.+Dt*FMath::Max(Velocity.Size(),LogVelocity.Size());
    if(Continuous)LogDistanceM+=.5*(Velocity.Size()+LogVelocity.Size())*Dt;
    bLastLogLever=M->GetHandbrakeInput();
    Telemetry.Appendf(TEXT(",%s,%.6f,%.3f,%d,%d,%d,%.3f,%.3f,"),TelemetryVenue(),
        LogLastTime<0.?0.:Dt,LogDistanceM,bLogMarkPending?LogMarker:0,int32(bLastLogLever),M->RallyBrakeLevel,
        RoadWheelAngle(),GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    if(Local.X>1.)Telemetry.Appendf(TEXT("%.4f"),FMath::RadiansToDegrees(FMath::Atan2(Local.Y,Local.X)));
    if(Continuous) {
        const FVector G=Pose.UnrotateVector(Velocity-LogVelocity)/(Dt*9.80665);
        Telemetry.Appendf(TEXT(",%.5f,%.5f,%.5f"),G.X,G.Y,G.Z);
    } else Telemetry+=TEXT(",,,");
    Telemetry+=TEXT(",");
    if(bOnCircuit)Telemetry.Appendf(TEXT("%.4f"),CurrentLapTime);
    Telemetry+=TEXT(",");
    if(HillCourse)Telemetry.Appendf(TEXT("%.3f"),Hill.DistanceM);
    else if(bOnCircuit && bTrackDistanceValid)Telemetry.Appendf(TEXT("%.3f"),LastTrackDistance*.01f);
    Telemetry+=TEXT(",");
    const auto& Reading=M->PowerReading;
    if(bLogEveryFrame && Reading && Reading->PhysicsLog && Reading->PhysicsLog->HasLast)
        Telemetry.Appendf(TEXT("%llu"),Reading->PhysicsLog->Last.Step);
    LogLastTime=Now;
    LogVelocity=Velocity;
    LogPosition=Position;
    for(int I=0;I<4;++I) {
        const auto& W=M->GetWheelState(I);
        if(!W.bIsValid || !M->Wheels[I]){Telemetry+=TEXT(",,,,,unknown");continue;}
        const auto* Wheel=M->Wheels[I].Get();
        const double Tread=Wheel->GetWheelAngularVelocity()*Wheel->WheelRadius*.01;
        // Chaos reports tread minus road speed in the steered wheel frame.
        const double Delta=W.SlipMagnitude*.01;
        const double Road=Tread-Delta;
        Telemetry.Appendf(TEXT(",%.4f,"),Tread);
        if(W.bInContact && FMath::Abs(Road)>2.5)Telemetry.Appendf(TEXT("%.4f"),Delta/Road);
        Telemetry+=TEXT(",");
        if(W.bInContact)Telemetry.Appendf(TEXT("%.4f"),FMath::RadiansToDegrees(W.SlipAngle));
        Telemetry.Appendf(TEXT(",%.3f,%s"),ReadCorner(I).CompressionCm,LogSurface(*this,W));
    }
#if PLATFORM_WINDOWS
    if(bLogEveryFrame && bTestMode && Reading && Reading->PhysicsLog && !bSetupOpen){
        // A separate virtual wheel, reset with the physics vehicle. Never open
        // a device in a scripted drive or infer motor output from the command.
        auto& Probe=Reading->PhysicsLog->TestWheel;
        if(!Probe) Probe=MakeShared<FWheelForce>();
        const auto Input=FWheelForceInput::Read(*this);
        const float Command=Probe->Update(Input,Steering,Continuous?float(Dt):0.f,50);
        Telemetry+=TEXT(",virtual");
        Probe->AppendTelemetry(Telemetry,Input,Steering,50,Command);
        Telemetry+=TEXT(",,");
    } else if(bLogEveryFrame && WinWheel && !WinWheel->ForceChannels.IsEmpty()){
        Telemetry+=WinWheel->ForceChannels;
    } else
#endif
        Telemetry+=TEXT(",off,,,,,,,,,,,,,");
    Telemetry+=TEXT("\n");
}

void ACarPawn::MarkTelemetry()
{
    if(bSetupOpen || bLogMarkPending || bLogWriteFailed)return;
    ++LogMarker;
    LogMarkerTime=GetWorld()->GetTimeSeconds();
    bLogMarkPending=true;
    const auto& Reading=CastChecked<UCarMovement>(Movement())->PowerReading;
    if(Reading && Reading->PhysicsLog && bLogEveryFrame)Reading->PhysicsLog->Marker.Store(LogMarker);
}

void ACarPawn::ShowTelemetryFolder()
{
    FlushTelemetry();
    if(!bTestMode)FPlatformProcess::ExploreFolder(*FPaths::ConvertRelativePathToFull(FPaths::GetPath(TelemetryPath)));
}

// A review is a portable, offline snapshot. Bound the memory used on long
// drives and leave the full recording in the CSV. Never interpolate file
// contents into executable script or markup as unescaped strings.
static bool ReadLogWindow(const FString& Path,TArray<uint8>& Bytes,bool& Trimmed)
{
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
    if(!Reader)return false;
    constexpr int32 Limit=24*1024*1024;
    const int64 Size=Reader->TotalSize();
    if(Size<=0)return false;
    Trimmed=Size>Limit;
    if(!Trimmed) {
        Bytes.SetNumUninitialized(int32(Size));
        Reader->Serialize(Bytes.GetData(),Size);
    } else {
        Bytes.SetNumUninitialized(4096);
        Reader->Serialize(Bytes.GetData(),Bytes.Num());
        const int32 Header=Bytes.Find(uint8('\n'))+1;
        if(!Header)return false;
        Reader->Seek(Size-Limit);
        Bytes.SetNumUninitialized(Header+Limit);
        Reader->Serialize(Bytes.GetData()+Header,Limit);
        int32 Start=Header;
        while(Start<Bytes.Num() && Bytes[Start++]!='\n'){}
        Bytes.RemoveAt(Header,Start-Header,EAllowShrinking::No);
    }
    return !Reader->IsError();
}

void ACarPawn::ReviewTelemetry()
{
    OpenControls();
    if(QuickPage!=EQuickPage::Controls)return;
    FlushTelemetry();
    const FString Path=FPaths::ConvertRelativePathToFull(TelemetryPath);
    FString Page;
    TArray<uint8> Samples,Setups;
    bool Trimmed=false;
    if(!FFileHelper::LoadFileToString(Page,*(FPaths::ProjectContentDir()/TEXT("Data/telemetry.html"))) ||
       !Page.Contains(TEXT("__CAR_CSV__")) || !ReadLogWindow(Path,Samples,Trimmed)) {
        LogMessage=TEXT("Check log folder");
        return;
    }
    FFileHelper::LoadFileToArray(Setups,*(Path+TEXT(".setups.jsonl")));
    TArray<uint8> Physics;
    bool PhysicsTrimmed=false;
    const FString ProPath=Path+TEXT(".physics.csv");
    if(IFileManager::Get().FileExists(*ProPath) && ReadLogWindow(ProPath,Physics,PhysicsTrimmed))
        Page.ReplaceInline(TEXT("__CAR_PHYSICS__"),*FBase64::Encode(Physics));
    Trimmed|=PhysicsTrimmed;
    Page.ReplaceInline(TEXT("__CAR_NAME__"),*FPaths::GetCleanFilename(Path));
    Page.ReplaceInline(TEXT("__CAR_TRIM__"),Trimmed?TEXT("yes"):TEXT("no"));
    Page.ReplaceInline(TEXT("__CAR_SETUPS__"),*FBase64::Encode(Setups));
    Page.ReplaceInline(TEXT("__CAR_CSV__"),*FBase64::Encode(Samples));
    const FString Report=FPaths::ChangeExtension(Path,TEXT("html"));
    if(!FFileHelper::SaveStringToFile(Page,*Report,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {
        LogMessage=TEXT("Report write failed");
        return;
    }
    LogMessage=TEXT("Report saved");
    if(!bTestMode && !FPlatformProcess::LaunchFileInDefaultExternalApplication(*Report))
        ShowTelemetryFolder();
}
