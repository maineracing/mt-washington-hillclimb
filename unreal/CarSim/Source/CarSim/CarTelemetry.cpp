#include "CarLab.h"
#include "CarPerformanceLab.h"
#include "CarLogBuffer.h"
#include "Tasks/Pipe.h"
#include "Misc/ScopeLock.h"
#include "Async/Async.h"
#include "CarRoadSurface.h"
#include "CornerRoad.h"
#include "SurfaceLab.h"
#include "CarDirtGround.h"
#include "CarMovement.h"
#include "CarPhysicsLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformTime.h"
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
    if(Dropped.Load() && !Car.bLogDataLost) {
        Car.bLogDataLost=true;
        UE_LOG(LogTemp,Error,TEXT("Physics recording queue overflowed"));
    }
    if(Car.TelemetryPath.IsEmpty() || (Samples.IsEmpty() && Buffer.IsEmpty()))return;
    if(!Car.bPhysicsHeaderQueued) {
        Car.bPhysicsHeaderQueued=true;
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
        Buffer+=TEXT(",FL_pre_bar_N,FR_pre_bar_N,impacts");
        Buffer+=TEXT("\n");
    }
    bool ContainsMarker=false;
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
        Buffer+=TEXT(",");
        if(Samples.IsEmpty()){
            Buffer+=Car.PhysicsHits;
            Car.PhysicsHits.Reset();
        }
        Buffer+=TEXT("\n");
        if(S.Marker && S.Marker==Car.PhysicsMarkerPending) {
            ContainsMarker=true;
            Car.PhysicsMarkerPending=0;
            Flush=true;
        }
        Last=S;
        HasLast=true;
    }
    if((Flush || Buffer.Len()>=128*1024) && !Buffer.IsEmpty()) {
        Car.QueueTelemetry(ACarPawn::ELogFile::Physics,Buffer,ContainsMarker);
        Buffer.Reset();
    }
}

// The pawn owns the writer. Only the game thread submits work. Tasks have no
// prerequisites so the pipe preserves submission order, including review requests.
// The writer outlives all of its tasks, even during an unexpected world teardown.
struct FCarLogWriter
{
    explicit FCarLogWriter(const FString& InPath) : Path(InPath) {}
    ~FCarLogWriter() { Pipe.WaitUntilEmpty(); }

    const FString Path;
    CarLog::FStream Driver,Physics,Setup;
    UE::Tasks::FPipe Pipe{TEXT("Car recording")};
    std::atomic<double> RetryAt{0.};
    int32 WriteAttempts=0,GameThreadAttempts=0;

    // A fast headless drive can submit multiple chunks while one flush is
    // still in progress. Collect them into the next task and flush each file
    // once. The lock only protects handoff, never the actual I/O.
    struct FChunk
    {
        CarLog::FStream* Stream;
        std::vector<uint8> Bytes;
    };
    using FBatch=TArray<FChunk>;
    FCriticalSection Handoff;
    TSharedPtr<FBatch,ESPMode::ThreadSafe> Collecting;

    void Submit(CarLog::FStream& Stream,std::vector<uint8>&& Bytes)
    {
        TSharedPtr<FBatch,ESPMode::ThreadSafe> Batch;
        {
            FScopeLock Lock(&Handoff);
            if(Collecting){
                Collecting->Add(FChunk{&Stream,MoveTemp(Bytes)});
                return;
            }
            Batch=MakeShared<FBatch,ESPMode::ThreadSafe>();
            Batch->Add(FChunk{&Stream,MoveTemp(Bytes)});
            Collecting=Batch;
        }
        Pipe.Launch(UE_SOURCE_LOCATION,[this,Batch]{
            {
                FScopeLock Lock(&Handoff);
                if(Collecting==Batch)Collecting.Reset();
            }
            for(auto& Chunk:*Batch)
                Chunk.Stream->Append(MoveTemp(Chunk.Bytes));
            Pump(false);
        },UE::Tasks::ETaskPriority::BackgroundNormal);
    }

    void Seal()
    {
        // No later submission may join a task preceding a report request.
        FScopeLock Lock(&Handoff);
        Collecting.Reset();
    }

    bool Pump(bool Force)
    {
        const double Now=FPlatformTime::Seconds();
        auto& Files=FPlatformFileManager::Get().GetPlatformFile();
        double Next=0.;
        auto Write=[&](CarLog::FStream& File,const TCHAR* Suffix){
            if(!File.Pump(Now,Force,[&]{
                ++WriteAttempts;
                if(IsInGameThread())++GameThreadAttempts;
                return TUniquePtr<IFileHandle>(Files.OpenWrite(*(Path+Suffix),true,true));
            })) Next=Next ? FMath::Min(Next,File.RetryAt) : File.RetryAt;
        };
        Write(Driver,TEXT(""));
        Write(Physics,TEXT(".physics.csv"));
        Write(Setup,TEXT(".setups.jsonl"));
        RetryAt.store(Next);
        return Next==0.;
    }

    void Flush(bool Force)
    {
        Pipe.Launch(UE_SOURCE_LOCATION,[this,Force]{ Pump(Force); },UE::Tasks::ETaskPriority::BackgroundNormal);
    }
};

void ACarPawn::QueueTelemetry(ELogFile File,const FString& Text,bool Marker)
{
    static const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("CarPerformance"));
    const double Start=Measure?FPlatformTime::Seconds():0.;
    FCarLogWriter* Writer=LogWriter.Get();
    CarLog::FStream* Stream=File==ELogFile::Driver ? &Writer->Driver :
        File==ELogFile::Physics ? &Writer->Physics : &Writer->Setup;
    FTCHARToUTF8 Bytes(*Text);
    if(Stream->Reserve(Bytes.Length(),Marker)){
        const auto* Data=reinterpret_cast<const uint8*>(Bytes.Get());
        Writer->Submit(*Stream,std::vector<uint8>(Data,Data+Bytes.Length()));
    }else{
        if(!bLogDataLost) UE_LOG(LogTemp,Error,TEXT("Telemetry backlog full. Discarding whole batches"));
        bLogDataLost=true;
    }
    if(Measure)FCarPerformanceLab::AddTelemetryTime(FPlatformTime::Seconds()-Start);
}

bool ACarPawn::LogMarkerSaving() const
{
    return LogMarkerPending() || (LogWriter && (LogWriter->Driver.MarkerSaving() || LogWriter->Physics.MarkerSaving()));
}

void ACarPawn::TickTelemetryWriter()
{
    if(!LogWriter)return;
    const double RetryAt=LogWriter->RetryAt.load();
    if(RetryAt && !bLogWriteFailed){
        LogMessage.Reset();
        UE_LOG(LogTemp,Warning,TEXT("Telemetry pending. Retrying %s"),*TelemetryPath);
    }else if(!RetryAt && bLogWriteFailed){
        LogMessage.Reset();
        UE_LOG(LogTemp,Log,TEXT("Telemetry backlog written for %s"),*TelemetryPath);
    }
    bLogWriteFailed=RetryAt!=0.;
    if(RetryAt && FPlatformTime::Seconds()>=RetryAt && !LogWriter->Pipe.HasWork())
        LogWriter->Flush(false);
}

void ACarPawn::FinishTelemetry()
{
    if(!LogWriter)return;
    FlushTelemetry();
    // Normal exit is the only blocking boundary. Pending partial writes get
    // one last attempt without sleeping or waiting for the retry interval.
    LogWriter->Flush(true);
    LogWriter->Pipe.WaitUntilEmpty();
    const auto& Driver=LogWriter->Driver;
    const auto& Physics=LogWriter->Physics;
    const auto& Setup=LogWriter->Setup;
    bLogWriteFailed=Driver.Outstanding() || Physics.Outstanding() || Setup.Outstanding();
    if(bTestMode)
        UE_LOG(LogTemp,Display,TEXT("Recording drained: writes=%d game_thread=%d driver=%lld physics=%lld setup=%lld"),
            LogWriter->WriteAttempts,LogWriter->GameThreadAttempts,int64(Driver.Submitted),int64(Physics.Submitted),int64(Setup.Submitted));
    if(bLogWriteFailed || bLogDataLost || LogMarkerSaving())
        UE_LOG(LogTemp,Error,TEXT("Incomplete telemetry. Unconfirmed bytes driver=%llu physics=%llu setup=%llu, rejected bytes=%llu, pending marker=%d, prior overflow=%d"),
            uint64(Driver.Outstanding()),uint64(Physics.Outstanding()),uint64(Setup.Outstanding()),
            uint64(Driver.RejectedBytes+Physics.RejectedBytes+Setup.RejectedBytes),
            LogMarkerSaving()?LogMarker:0,int32(bLogDataLost));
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
    Telemetry+=TEXT(",ffb_source,ffb_turn,ffb_front_use,ffb_rear_slip_deg,ffb_grip,ffb_counter,ffb_rut_mm,ffb_groove,ffb_impact,ffb_road,ffb_limit_pct,ffb_command,ffb_motor_request,ffb_api_ok,impacts\n");
    bLogEveryFrame=FParse::Param(FCommandLine::Get(),TEXT("CarLogEveryFrame"));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Telemetry");
    IFileManager::Get().MakeDirectory(*Dir,true);
    const FString Stem=Dir/(FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))+
        FString::Printf(TEXT("_%u"),FPlatformProcess::GetCurrentProcessId()));
    TelemetryPath=Stem+TEXT(".csv");
    for(int32 I=1; FPaths::FileExists(TelemetryPath) || FPaths::FileExists(TelemetryPath+TEXT(".physics.csv")) ||
        FPaths::FileExists(TelemetryPath+TEXT(".setups.jsonl")); ++I)
        // Keep the final component numeric for recording readers and sync.
        TelemetryPath=Stem+FString::Printf(TEXT("%04d.csv"),I);
    LogWriter=MakeShared<FCarLogWriter>(TelemetryPath);
}

static const TCHAR* LogSurface(const ACarPawn& Car,const FWheelStatus& W)
{
    if(!W.bIsValid)return TEXT("unknown");
    if(!W.bInContact)return TEXT("air");
    if(Car.OnRally() || (Car.HillCourse && Car.HillCourse->IsRallyStage())){
        const auto& Active=CornerRoad::Site(Car.OnRally());
        if(Active){
            const auto Sample=Active->Find(W.ContactPoint);
            if(Sample.Valid)return CornerRoad::Tag(Sample.Mix);
        }
    }
    if(Car.bDirtPad && Car.bSurfaceSite)return SurfaceLab::FromWorld(W.ContactPoint).Label();
    const FName Material=W.PhysMaterial.IsValid()?W.PhysMaterial->GetFName():NAME_None;
    const TCHAR* Dry=CarRoadSurface::Label(Material);
    return Car.bDirtPad?CarRoadSurface::PadLabel(DirtGround::Wetness(W.ContactPoint),Car.OnSnow(),Dry):Dry;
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
    Telemetry+=TEXT(",");
    Telemetry+=DrivingHits;
    DrivingHits.Reset();
    Telemetry+=TEXT("\n");
}

void ACarPawn::MarkTelemetry()
{
    if(bSetupOpen || LogMarkerPending())return;
    ++LogMarker;
    LogMarkerTime=GetWorld()->GetTimeSeconds();
    bLogMarkPending=true;
    const auto& Reading=CastChecked<UCarMovement>(Movement())->PowerReading;
    if(Reading && Reading->PhysicsLog && bLogEveryFrame) {
        PhysicsMarkerPending=LogMarker;
        Reading->PhysicsLog->Marker.Store(LogMarker);
    }
}

void ACarPawn::ShowTelemetryFolder()
{
    FlushTelemetry();
    if(!bTestMode)FPlatformProcess::ExploreFolder(*FPaths::ConvertRelativePathToFull(FPaths::GetPath(TelemetryPath)));
}

// A review is a portable, offline snapshot. Bound the memory used on long
// drives and leave the full recording in the CSV. Never interpolate file
// contents into executable script or markup as unescaped strings.
static bool ReadLogWindow(const FString& Path,int64 Size,TArray<uint8>& Bytes,bool& Trimmed)
{
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path,FILEREAD_AllowWrite));
    if(!Reader)return false;
    constexpr int32 Limit=24*1024*1024;
    if(Size<=0 || Reader->TotalSize()<Size)return false;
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

// Capture committed byte counts at flush time. A resumed drive may append while
// the worker builds this snapshot. Never read a UObject on the worker thread.
static FString WriteReview(const FString& Path,const FString& Report,int64 DriverSize,int64 PhysicsSize,int64 SetupSize)
{
    FString Page;
    TArray<uint8> Samples,Physics,Setups;
    bool Trimmed=false,PhysicsTrimmed=false;
    if(!FFileHelper::LoadFileToString(Page,*(FPaths::ProjectContentDir()/TEXT("Data/telemetry.html"))) ||
       !ReadLogWindow(Path,DriverSize,Samples,Trimmed))return TEXT("Check log folder");
    if(PhysicsSize && !ReadLogWindow(Path+TEXT(".physics.csv"),PhysicsSize,Physics,PhysicsTrimmed))
        return TEXT("Physics read failed");
    if(SetupSize<=0 || SetupSize>MAX_int32)return TEXT("Setup read failed");
    TUniquePtr<FArchive> Settings(IFileManager::Get().CreateFileReader(*(Path+TEXT(".setups.jsonl")),FILEREAD_AllowWrite));
    if(!Settings || Settings->TotalSize()<SetupSize)return TEXT("Setup read failed");
    Setups.SetNumUninitialized(int32(SetupSize));
    Settings->Serialize(Setups.GetData(),SetupSize);
    if(Settings->IsError())return TEXT("Setup read failed");

    const FString Name=FPaths::GetCleanFilename(Path).Replace(TEXT("&"),TEXT("&amp;"))
        .Replace(TEXT("\""),TEXT("&quot;")).Replace(TEXT("<"),TEXT("&lt;")).Replace(TEXT(">"),TEXT("&gt;"));
    const FString Temp=Report+TEXT(".tmp");
    auto& Files=IFileManager::Get();
    TUniquePtr<FArchive> Writer(Files.CreateFileWriter(*Temp));
    if(!Writer)return TEXT("Report write failed");
    auto Text=[&](const FString& Part){
        FTCHARToUTF8 Bytes(*Part);
        Writer->Serialize((void*)Bytes.Get(),Bytes.Length());
    };
    int32 Offset=0;
    auto Until=[&](const TCHAR* Token){
        const int32 End=Page.Find(Token,ESearchCase::CaseSensitive,ESearchDir::FromStart,Offset);
        if(End==INDEX_NONE)return false;
        Text(Page.Mid(Offset,End-Offset));
        Offset=End+FCString::Strlen(Token);
        return true;
    };
    // All but the last block must end on a complete Base64 triplet.
    auto Payload=[&](const TCHAR* Token,const TArray<uint8>& Data){
        if(!Until(Token))return false;
        constexpr int32 Block=3*16384;
        for(int32 I=0;I<Data.Num();){
            const int32 Count=FMath::Min(Block,Data.Num()-I);
            Text(FBase64::Encode(Data.GetData()+I,Count));
            if(Writer->IsError())return false;
            I+=Count;
        }
        return true;
    };
    bool Ok=Until(TEXT("__CAR_NAME__"));
    Text(Name);
    Ok=Ok && Until(TEXT("__CAR_TRIM__"));
    Text(Trimmed || PhysicsTrimmed ? TEXT("yes") : TEXT("no"));
    Ok=Ok && Payload(TEXT("__CAR_CSV__"),Samples) && Payload(TEXT("__CAR_PHYSICS__"),Physics)
        && Payload(TEXT("__CAR_SETUPS__"),Setups);
    if(Ok)Text(Page.Mid(Offset));
    Ok=Writer->Close() && Ok;
    Writer.Reset();
    if(Ok && Files.Move(*Report,*Temp))return FString();
    Files.Delete(*Temp);
    return TEXT("Report write failed");
}

void ACarPawn::ReviewTelemetry()
{
    if(!LogWriter || !SelectQuickPage(EQuickPage::Controls) || bReportPending)return;
    FlushTelemetry();
    if(bLogDataLost || LogMarkerPending()) {
        LogMessage=bLogDataLost?TEXT("Log incomplete"):TEXT("Log pending");
        return;
    }
    const FString Path=FPaths::ConvertRelativePathToFull(TelemetryPath);
    const FString Report=FPaths::ChangeExtension(Path,TEXT("html"));
    bReportPending=true;
    LogMessage=TEXT("Saving report");
    TWeakObjectPtr<ACarPawn> WeakCar(this);
    auto Complete=[WeakCar,Path,Report](const FString& Error){
        AsyncTask(ENamedThreads::GameThread,[WeakCar,Path,Report,Error]{
            auto* Car=WeakCar.Get();
            if(!Car || Car->IsActorBeingDestroyed() || !Car->HasActorBegunPlay())return;
            Car->bReportPending=false;
            if(FPaths::ConvertRelativePathToFull(Car->TelemetryPath)!=Path)return;
            Car->LogMessage=Error.IsEmpty()?FString(TEXT("Report saved")):Error;
            if(Error.IsEmpty() && !Car->bTestMode && !FPlatformProcess::LaunchFileInDefaultExternalApplication(*Report))
                Car->ShowTelemetryFolder();
        });
    };
    // Capture the exact prefix in submission order, even if driving resumes
    // before the flush completes. A long HTML export must not stall the pipe.
    FCarLogWriter* Writer=LogWriter.Get();
    Writer->Seal();
    Writer->Pipe.Launch(UE_SOURCE_LOCATION,[Writer,Path,Report,Complete]{
        if(!Writer->Pump(true)){
            Complete(TEXT("Log pending"));
            return;
        }
        Async(EAsyncExecution::ThreadPool,[Path,Report,Complete,DriverSize=Writer->Driver.Committed.load(),
                PhysicsSize=Writer->Physics.Committed.load(),SetupSize=Writer->Setup.Committed.load()]{
            Complete(WriteReview(Path,Report,DriverSize,PhysicsSize,SetupSize));
        });
    },UE::Tasks::ETaskPriority::BackgroundNormal);
}
