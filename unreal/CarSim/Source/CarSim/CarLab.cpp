#include "CarLab.h"
#include "Animation/AnimNodeBase.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "MortonRide.h"
#include "MortonBalance.h"
#include "CarCone.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif
#include "CarHillFilm.h"
#include "CarDrivingAudio.h"
#include "CarTireEffects.h"
#include "CarMovement.h"
#include "CarPhysicsLog.h"
#include "Midnight2026.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/Skeleton.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PBDRigidsSolver.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DrawDebugHelpers.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "UObject/ConstructorHelpers.h"

static const TCHAR* Corners[]={TEXT("FL"),TEXT("FR"),TEXT("RL"),TEXT("RR")};

static void WheelDefaults(UChaosVehicleWheel* W,bool Front) {
    W->WheelRadius=32.5f; W->WheelWidth=28; W->WheelMass=Front?42:40;
    W->AxleType=Front?EAxleType::Front:EAxleType::Rear;
    W->bAffectedByEngine=true; W->bAffectedByBrake=true;
    W->bAffectedBySteering=Front; W->MaxSteerAngle=Front?30:0;
    W->bAffectedByHandbrake=!Front;
    W->MaxBrakeTorque=Front?1500:1000; W->MaxHandBrakeTorque=Front?0.f:4200.f;
    // UE 5.8 converts this wheel property by 100 before multiplying by
    // compression in cm. A 50,000 N/m physical wheel rate therefore uses 500
    // here; see UChaosVehicleWheel::FillSuspensionSetup in the installed engine.
    W->SpringRate=500; W->SpringPreload=0;
    W->SuspensionMaxRaise=8; W->SuspensionMaxDrop=12;
    W->SuspensionDampingRatio=.45f; W->SuspensionSmoothing=0;
    W->WheelLoadRatio=1; W->RollbarScaling=0;
    W->FrictionForceMultiplier=1; W->CorneringStiffness=1000;
    W->bABSEnabled=true; W->bTractionControlEnabled=false;
    W->SweepShape=ESweepShape::Raycast;
}
UCarFrontWheel::UCarFrontWheel(){WheelDefaults(this,true);}
UCarRearWheel::UCarRearWheel(){WheelDefaults(this,false);}

bool FCarAnimProxy::Evaluate(FPoseContext& Output) {
    Output.ResetToRefPose();
    const FBoneContainer& Bones=Output.Pose.GetBoneContainer();
    const auto& Reference=Bones.GetReferenceSkeleton();
    auto apply=[&](FName Name,const FVector& Translation,const FQuat& Rotation){
        const int32 MeshIndex=Reference.FindBoneIndex(Name);
        if(MeshIndex==INDEX_NONE)return;
        const FCompactPoseBoneIndex Index=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
        if(Index.GetInt()==INDEX_NONE)return;
        FTransform& T=Output.Pose[Index];
        T.AddToTranslation(Translation);
        T.SetRotation((Rotation*T.GetRotation()).GetNormalized());
    };
    const auto& Wheels=GetWheelAnimData();
    static const FName Springs[] = {TEXT("suspension_FL"), TEXT("suspension_FR"), TEXT("suspension_RL"), TEXT("suspension_RR")};
    static const FName Knuckles[] = {TEXT("steer_FL"), TEXT("steer_FR"), TEXT("steer_RL"), TEXT("steer_RR")};
    for(int i=0;i<FMath::Min(4,Wheels.Num());++i){
        apply(Springs[i],Wheels[i].LocOffset,FQuat::Identity);
        apply(Knuckles[i],FVector::ZeroVector,FRotator(0,Wheels[i].RotOffset.Yaw,0).Quaternion());
        apply(Wheels[i].BoneName,FVector::ZeroVector,FRotator(Wheels[i].RotOffset.Pitch,0,0).Quaternion());
    }
    return true;
}
void UCarAnimInstance::NativeInitializeAnimation(){
    UAnimInstance::NativeInitializeAnimation();
    if(AActor* Owner=GetOwningActor())if(auto* M=Owner->FindComponentByClass<UChaosWheeledVehicleMovementComponent>()){
        SetWheeledVehicleComponent(M);Proxy.SetWheeledVehicleComponent(M);
    }
}

static void ConfigurePowertrain(UChaosWheeledVehicleMovementComponent* M, bool Race, bool Road, float LabTorque)
{
    auto& Engine = M->EngineSetup;
    auto& Box = M->TransmissionSetup;
    auto* Curve = Engine.TorqueCurve.GetRichCurve();
    Curve->Reset();
    Engine.MaxTorque = Race ? Midnight2026::TorqueNm : LabTorque;
    Engine.MaxRPM = Race ? Midnight2026::Redline : 6500.f;
    Engine.EngineIdleRPM = Race ? 1500 : 900;
    Engine.EngineBrakeEffect = Race ? .022f : .05f;
    Box.FinalRatio = Road ? Midnight2026::FinalDrive : 3.9f;
    Box.ChangeUpRPM = Race ? 8050 : 5800;
    Box.ChangeDownRPM = Race ? 5150 : Road ? 3000 : 1800;
    Box.GearChangeTime = Race ? .06f : .15f;
    if (Race) {
        // Chaos resamples at 475 rpm. These are Nm; the engine normalizes
        // them internally. Roll torque off above peak to stay near 500 kW.
        constexpr float Nm[] = {120,160,210,270,330,425,555,710,840,905,922,
            907,832,771,715,668,624,581,534,484,430};
        for (int32 I=0; I<UE_ARRAY_COUNT(Nm); ++I) Curve->AddKey(475.f*I,Nm[I]);
        // Estimate overall ratios from steady RPM/speed pairs, using 650 mm tires.
        Box.ForwardGearRatios = {3.12f,2.28f,1.77f,1.44f,1.21f,1.06f};
    } else {
        Curve->AddKey(0,.4f); Curve->AddKey(1000,.65f); Curve->AddKey(3000,1);
        Curve->AddKey(5000,.95f); Curve->AddKey(6500,.7f);
        Box.ForwardGearRatios = {3.2f,2.1f,1.5f,1.1f,.9f,.75f};
    }
}

ACarPawn::ACarPawn(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<UCarMovement>(VehicleMovementComponentName)) {
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    if(auto* ChassisMesh=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/VehicleLab/SK_Midnight.SK_Midnight"),nullptr,LOAD_NoWarn))GetMesh()->SetSkeletalMesh(ChassisMesh);
    GetMesh()->SetCollisionProfileName(TEXT("Vehicle"));
    GetMesh()->SetSimulatePhysics(true);
    GetMesh()->SetEnableGravity(true);
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    GetMesh()->SetAnimInstanceClass(UCarAnimInstance::StaticClass());
    GetMesh()->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    GetMesh()->SetLinearDamping(.01f);GetMesh()->SetAngularDamping(.01f);
    Exterior=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MidnightExterior"));
    Exterior->SetupAttachment(GetMesh());
    Exterior->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Exterior->BodyInstance.bAutoWeld=false;
    Exterior->SetGenerateOverlapEvents(false);
    Exterior->SetCanEverAffectNavigation(false);
    Exterior->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/VehicleLab/SM_MidnightBody.SM_MidnightBody")));
    WheelHardware=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WheelHardware"));
    WheelHardware->SetupAttachment(GetMesh());
    WheelHardware->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WheelHardware->SetGenerateOverlapEvents(false);
    WheelHardware->SetCanEverAffectNavigation(false);
    WheelHardware->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/VehicleLab/SK_MidnightHardware.SK_MidnightHardware")));
    CreateDriver();
    auto* M=Movement();
    for(int i=0;i<4;++i){
        FChaosWheelSetup W;W.WheelClass=i<2?UCarFrontWheel::StaticClass():UCarRearWheel::StaticClass();
        W.BoneName=FName(*FString::Printf(TEXT("wheel_%s"),Corners[i]));M->WheelSetups.Add(W);
    }
    M->Mass=1120;M->bEnableCenterOfMassOverride=true;M->CenterOfMassOverride=DesiredCOM();
    M->DragCoefficient=.3f;M->DownforceCoefficient=0;M->ChassisWidth=185;M->ChassisHeight=120;
    M->SleepThreshold=0;
    M->DifferentialSetup.DifferentialType=EVehicleDifferential::AllWheelDrive;
    M->DifferentialSetup.FrontRearSplit=.5f;
    ConfigurePowertrain(M,false,false,EngineTorqueNm);
    M->TransmissionSetup.bUseAutoReverse=false;
    M->bReverseAsBrake=false;
    M->SteeringSetup.SteeringType=ESteeringType::Ackermann;
    CameraBoom=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(GetMesh());CameraBoom->TargetArmLength=600;
    CameraBoom->SetRelativeLocation(FVector(0,0,110));CameraBoom->SetRelativeRotation(FRotator(-14,0,0));
    CameraBoom->bInheritPitch=false;CameraBoom->bInheritRoll=false;CameraBoom->bEnableCameraLag=true;CameraBoom->CameraLagSpeed=8;
    CameraBoom->bDoCollisionTest=false;
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));Camera->SetupAttachment(CameraBoom);
    Camera->FieldOfView=70;
}
UChaosWheeledVehicleMovementComponent* ACarPawn::Movement() const {return CastChecked<UChaosWheeledVehicleMovementComponent>(GetVehicleMovement());}
FVector ACarPawn::DesiredCOM() const {return FVector(-131.5f+267.5f*FrontWeightFraction,LateralCenterOfGravityCm,CenterOfGravityHeightCm);}
FCarCornerReading ACarPawn::ReadCorner(int32 WheelIndex) const {
    FCarCornerReading Corner;
    const auto* M=Movement();
    if(!M->Wheels.IsValidIndex(WheelIndex)||!M->Wheels[WheelIndex])return Corner;
    const auto& S=M->GetWheelState(WheelIndex);
    if(!S.bIsValid)return Corner;
    Corner.Valid=true;
    Corner.InContact=S.bInContact;
    // WheelLoadRatio=1. The Race front bar is included in spring support. The tire
    // model receives the suspension support force on contact and zero in flight.
    Corner.LoadN=S.bInContact?FMath::Max(0.f,S.SpringForce/100.f):0.f;
    Corner.TravelUsed=FMath::Clamp(1.f-S.NormalizedSuspensionLength,0.f,1.f);
    const auto* Wheel=M->Wheels[WheelIndex].Get();
    Corner.CompressionCm=Corner.TravelUsed*(Wheel->SuspensionMaxRaise+Wheel->SuspensionMaxDrop);
    Corner.SlipDeg=FMath::Abs(FMath::RadiansToDegrees(S.SlipAngle));
    return Corner;
}
void ACarPawn::UpdateWheelHistory(){
    const double Now=GetWorld()->GetTimeSeconds();
    if(!WheelHistory.IsEmpty() && Now-WheelHistory.Last().Time<.05-1.e-5)return;
    int32 Expired=0;
    while(Expired<WheelHistory.Num() && Now-WheelHistory[Expired].Time>5.)++Expired;
    WheelHistory.RemoveAt(0,Expired,EAllowShrinking::No);
    auto& Sample=WheelHistory.AddDefaulted_GetRef();
    Sample.Time=Now;
    for(int32 I=0;I<4;++I)Sample.Corners[I]=ReadCorner(I);
}

void ACarPawn::ToggleWheelTelemetry(){
    if(Tour.Active)return;
    if(bHistoryOpen){OpenGarage();bWheelTelemetryOpen=true;return;}
    bWheelTelemetryOpen=!bWheelTelemetryOpen;
}
void ACarPawn::BeginPlay(){
    Super::BeginPlay();StartTransform=GetActorTransform();
    WheelHardware->SetLeaderPoseComponent(GetMesh());
    const UStaticMesh* Shell=Exterior->GetStaticMesh();
    if(Shell&&WheelHardware->GetSkeletalMeshAsset()){
        // Replace only the shell's slots. The original chassis, roll cage and
        // animated suspension and wheels remain on the existing physics rig.
        BrakeLampSlot=Exterior->GetMaterialIndex(TEXT("Lamp_StopSegments"));
        RunningLampSlot=Exterior->GetMaterialIndex(TEXT("Lamp_RedLED"));
        ReverseLampSlot=Exterior->GetMaterialIndex(TEXT("Lamp_ReverseBlade"));
        WhiteLampSlot=Exterior->GetMaterialIndex(TEXT("Lamp_WhiteLED"));
        for(const auto& Slot:Shell->GetStaticMaterials()){
            if(Slot.MaterialSlotName==TEXT("Lamp_StopSegments") || Slot.MaterialSlotName==TEXT("Glass_Windscreen") ||
               Slot.MaterialSlotName==TEXT("Lamp_ReverseBlade"))continue;
            const int32 Material=GetMesh()->GetMaterialIndex(Slot.MaterialSlotName);
            if(ensure(Material!=INDEX_NONE))
                for(int32 LOD=0;LOD<GetMesh()->GetNumLODs();++LOD)
                    GetMesh()->ShowMaterialSection(Material,INDEX_NONE,false,LOD);
        }
    }else{
        Exterior->SetVisibility(false);
        WheelHardware->SetVisibility(false);
    }
    bRaceHill = !FParse::Param(FCommandLine::Get(),TEXT("CarHillLab"));
    FString Test; bTestMode=FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test);
#if PLATFORM_WINDOWS
    if (!bTestMode || Test==TEXT("wheel_input") || Test==TEXT("preview") || Test==TEXT("menu"))
        WinWheel = MakeShared<FWinWheel>(bTestMode);
#endif
    FString CarKey;
    if (FParse::Value(FCommandLine::Get(),TEXT("CarModel="),CarKey)) {
        if (CarKey==TEXT("street271")) RoadCar=ERoadCar::Street;
        else if (CarKey==TEXT("rally360")) RoadCar=ERoadCar::Rally;
        else { UE_LOG(LogTemp,Error,TEXT("Invalid CarModel %s"),*CarKey); FPlatformMisc::RequestExitWithStatus(false,2);return; }
        bRaceHill=true;
        SetCarDefaults();
    }
    FString StartupFile;
    const bool ExplicitSetup=FParse::Value(FCommandLine::Get(),TEXT("CarSetupFile="),StartupFile);
    if(CarKey.IsEmpty() && !bTestMode && !ExplicitSetup && !FParse::Param(FCommandLine::Get(),TEXT("CarHillLab")) &&
       !FParse::Param(FCommandLine::Get(),TEXT("CarNoStartupSetup")))
        LoadStartupSetup();
    FParse::Value(FCommandLine::Get(),TEXT("CarMass="),VehicleMassKg);
    FParse::Value(FCommandLine::Get(),TEXT("CarFrontWeight="),FrontWeightFraction);
    if(ExplicitSetup && !LoadSetupFile(StartupFile)){
        UE_LOG(LogTemp,Error,TEXT("Rejected startup setup file: %s"),*StartupFile);
        FPlatformMisc::RequestExitWithStatus(false,2);return;
    }
    AudioPreferencesPath=FPaths::ProjectSavedDir()/(bTestMode ? TEXT("Tests/audio_settings.json") : TEXT("Garage/audio.json"));
    LoadAudioPreferences();
    int32 BrakeLevel=1;
    if (!bTestMode)
        GConfig->GetBool(TEXT("VehicleLab.Rally"),TEXT("RoadWear"),bRoadWear,GGameUserSettingsIni);
    if (!bTestMode && GConfig->GetInt(TEXT("VehicleLab.Rally"),TEXT("Handbrake"),BrakeLevel,GGameUserSettingsIni))
        CastChecked<UCarMovement>(Movement())->SetRallyBrakeLevel(BrakeLevel);
    if (!bTestMode)
        GConfig->GetBool(TEXT("VehicleLab.HillClimb"),TEXT("Sequential"),bHillSequential,GGameUserSettingsIni);
    GConfig->GetBool(TEXT("VehicleLab.Circuit"),TEXT("ShowBestLapGhost"),Ghost.Enabled,GGameUserSettingsIni);
    if (GEngine->UseSound() && GetWorld()->AllowAudioPlayback() && GetWorld()->GetAudioDeviceRaw())
    {
        DrivingAudio = NewObject<UCarDrivingAudio>(this, TEXT("DrivingAudio"));
        DrivingAudio->SetupAttachment(GetMesh());
        DrivingAudio->RegisterComponent();
        DrivingAudio->StartVehicleAudio(*Movement());
    }
    UCarCone::PrepareFacility(GetWorld());
    if (FApp::CanEverRender() && !FCarHillFilm::Enabled()) {
        TireEffects=NewObject<UCarTireEffects>(this,TEXT("TireEffects"));
        TireEffects->RegisterComponent();
    }
    ApplySetup();
    Telemetry=TEXT("time_s,x_m,y_m,z_m,speed_m_s,roll_deg,pitch_deg,yaw_deg,throttle,brake,steer,FL_spring_force_N,FR_spring_force_N,RL_spring_force_N,RR_spring_force_N,FL_travel_cm,FR_travel_cm,RL_travel_cm,RR_travel_cm,setup_revision,driver_ai,lap,target_kmh,cross_track_m,limit_ai,front_slip_deg,rear_slip_deg,pace_scale,grip_backoff,FL_tire_load_N,FR_tire_load_N,RL_tire_load_N,RR_tire_load_N,profile,stage_s,station_m,practice_gate,recoveries,off_road,finished,gear,rpm,vx_m_s,vy_m_s,vz_m_s,downforce_N,race_drag_N,hill_offset_m,FL_contact,FR_contact,RL_contact,RR_contact,com_vz_m_s,road_vertical_curvature_m_inv,FL_brake_Nm,FR_brake_Nm,RL_brake_Nm,RR_brake_Nm,FL_abs,FR_abs,RL_abs,RR_abs,FL_drive_Nm,FR_drive_Nm,RL_drive_Nm,RR_drive_Nm,FL_spin_m_s,FR_spin_m_s,RL_spin_m_s,RR_spin_m_s,turbo_spool,filtered_pedal,engine_torque_Nm,target_gear\n");
    StartTelemetry();
    RememberSetup();
    EnableMenuInput();
    WriteSetupEvent();
    if(!bTestMode){RefreshBenchHistory();OpenGarage();}
    bHillRequested=FParse::Param(FCommandLine::Get(),TEXT("CarHillClimb"));
    bWheelFilmRequested=FParse::Param(FCommandLine::Get(),TEXT("CarWheelFilm"));
    bSpringFilmRequested=FParse::Param(FCommandLine::Get(),TEXT("CarSpringFilm"));
    bTourRequested = FParse::Param(FCommandLine::Get(),TEXT("CarTour"));
}
void ACarPawn::PossessedBy(AController* NewController){Super::PossessedBy(NewController);if(bSetupOpen)OpenGarage();}
static void ConfigureLateralSlip(UChaosVehicleWheel* Wheel, float PeakForceN, bool Road)
{
    auto* Curve = Wheel->LateralSlipGraph.GetRichCurve();
    Curve->Reset();
    if (!Road) return;

    // The curve describes force demand. Chaos still limits the combined drive,
    // brake and lateral forces using the instantaneous load and road friction.
    // UE 5.8 converts each curve unit to 10,000 kg cm/s² (100 N).
    const float Peak = PeakForceN / 100.f;
    Curve->AddKey(0.f, 0.f);
    Curve->AddKey(1.f, .30f * Peak);
    Curve->AddKey(2.f, .54f * Peak);
    Curve->AddKey(4.f, .80f * Peak);
    Curve->AddKey(8.f, Peak);
    Curve->AddKey(14.f, .95f * Peak);
    Curve->AddKey(20.f, .90f * Peak);
}

// Both ResetVehicleState and a setup change recreate the Chaos vehicle.
// Finish suspension traces before either path replaces the wheel simulation.
static void WaitForVehiclePhysics(UWorld* World)
{
    auto* Scene = World ? World->GetPhysicsScene() : nullptr;
    if (auto* Solver = Scene ? Scene->GetSolver() : nullptr)
        Solver->WaitOnPendingTasks_External();
}

void ACarPawn::ApplySetup(){
    if(RallyRoute)RallyRoute->GetOwner()->SetActorHiddenInGame(!OnRally());
    if(DirtSite)DirtSite->SetActorHiddenInGame(!bDirtPad);
    ResetGhostAttempt(false);
    VehicleMassKg=FMath::Clamp(VehicleMassKg,500.f,2500.f);
    FrontWeightFraction=FMath::Clamp(FrontWeightFraction,.3f,.7f);
    auto* M=Movement();
    const bool UseAuto = M->GetUseAutoGears();
    WaitForVehiclePhysics(GetWorld());
    FlushTelemetry();
    M->DestroyPhysicsState();M->Mass=VehicleMassKg;M->bEnableCenterOfMassOverride=true;
    // Chaos uses FrontRearSplit as the rear axle's share of AWD torque.
    const bool Race = UsesRaceCar();
    // Both race venues share the road setup. Hill Lab also uses road tires
    // and controls, while Circuit Lab retains the original pad calibration.
    const bool Road = Race || HillCourse;
    auto* Vehicle=CastChecked<UCarMovement>(M);
    Vehicle->bMidnight2026 = Race;
    const auto* Defaults = GetDefault<UChaosWheeledVehicleMovementComponent>();
    Vehicle->bRally = OnLooseCourse();
    Vehicle->MiniRallyRoad=OnRally() ? MiniRallyRoad : nullptr;
    Vehicle->bWinter = OnSnow();
    Vehicle->DirtBalance = DirtBalance;
    M->HandbrakeInputRate=Defaults->HandbrakeInputRate;
    if (OnLooseCourse()) {
        M->HandbrakeInputRate.RiseRate=12.f;
        M->HandbrakeInputRate.FallRate=16.f;
    }
    Vehicle->DriverAids = DriverAids;
    Vehicle->TireType = TireType;
    Vehicle->Handling=bTestMode ? Midnight2026::FHandling::ForTest() : Midnight2026::FHandling{};
    ConfigurePowertrain(M,Race,Road,EngineTorqueNm);
    const ERoadCar Active=Race ? RoadCar : ERoadCar::Midnight;
    const auto* Motor=RoadCars::Motor(Active);
    Vehicle->Handling.SelectCar(Active,VehicleMassKg,FrontWeightFraction);
    if (Motor) {
        auto& Engine=M->EngineSetup;
        auto& Box=M->TransmissionSetup;
        Engine.MaxTorque=Motor->PeakNm;
        Engine.MaxRPM=Motor->LimitRPM;
        Engine.EngineIdleRPM=Motor->IdleRPM;
        auto* Curve=Engine.TorqueCurve.GetRichCurve();
        Curve->Reset();
        for (int32 I=0;I<=20;++I) Curve->AddKey(I*Motor->LimitRPM/20.f,Motor->Torque[I]);
        if (Active==ERoadCar::Street) {
            Curve->AddKey(2000,Motor->PeakNm);
            Curve->AddKey(5200,Motor->PeakNm);
            Curve->AddKey(5600,344.6f);
        }
        Box.ForwardGearRatios.Reset();
        for (float Ratio:Motor->Gear) Box.ForwardGearRatios.Add(Ratio);
        Box.FinalRatio=Motor->FinalDrive;
        Box.ChangeUpRPM=Motor->UpRPM;
        Box.ChangeDownRPM=Motor->DownRPM;
        Box.GearChangeTime=Motor->ShiftSeconds;
    }
    if (Race && Vehicle->Handling.RoadShifts)
        M->TransmissionSetup.ChangeDownRPM=Vehicle->Handling.FirstDownRPM;
    M->DifferentialSetup.FrontRearSplit = Race ? .55f : HillCourse ? .65f : .5f;
    if (Motor) M->DifferentialSetup.FrontRearSplit=Active==ERoadCar::Street ? .50f : .52f;
    else if (OnLooseCourse() && DirtBalance!=EDirtBalance::Stable)
        M->DifferentialSetup.FrontRearSplit = DirtBalance==EDirtBalance::Loose ? .72f : .65f;
    M->SteeringInputRate.RiseRate = Road ? 7.f : Defaults->SteeringInputRate.RiseRate;
    M->SteeringInputRate.FallRate = Road ? 10.f : Defaults->SteeringInputRate.FallRate;
    M->BrakeInputRate.RiseRate = Road ? 11.f : Defaults->BrakeInputRate.RiseRate;
    // Chaos squares the engine request after the pedal ramp. Open the middle
    // of the road pedal so the driver can meter rear slip on corner exit.
    auto& Pedal = M->ThrottleInputRate;
    Pedal.RiseRate = Motor ? 4.f : Road ? 7.f : Defaults->ThrottleInputRate.RiseRate;
    Pedal.InputCurveFunction = Road ? EInputFunctionType::CustomCurve : EInputFunctionType::LinearFunction;
    auto* PedalCurve = Pedal.UserCurve.GetRichCurve();
    PedalCurve->Reset();
    if (Road) {
        PedalCurve->AddKey(0.f, 0.f);
        PedalCurve->AddKey(.25f, Motor ? .25f : .27f);
        if (Race && Vehicle->Handling.Response)
            PedalCurve->AddKey(.45f, Motor ? Motor->PedalMid : Vehicle->Handling.PedalMid);
        PedalCurve->AddKey(.65f, Motor ? .66f : .75f);
        PedalCurve->AddKey(1.f, 1.f);
    }
    M->CenterOfMassOverride=DesiredCOM();
    // This lab currently supports one active car. Configure wheel archetypes
    // before Chaos constructs its simulation so unit conversion and derived
    // damping are performed by the engine's normal setup path.
    auto* F=GetMutableDefault<UCarFrontWheel>();auto* R=GetMutableDefault<UCarRearWheel>();
    // Mutable archetypes are shared. Restore both dimensions on every switch.
    F->WheelRadius=R->WheelRadius=Active==ERoadCar::Street ? 32.165f : 32.5f;
    F->WheelWidth=R->WheelWidth=Active==ERoadCar::Street ? 23.5f : Active==ERoadCar::Rally ? 21.5f : 28.f;
    F->SpringRate=FrontSpringRate/100.f;R->SpringRate=RearSpringRate/100.f;
    F->SuspensionDampingRatio=FrontDampingRatio;R->SuspensionDampingRatio=RearDampingRatio;
    const bool Compliant=Race && Vehicle->Handling.Compliant;
    if (Compliant) R->SpringRate*=Vehicle->Handling.RearRateScale;
    if(Compliant && MortonRide::Active(OnRally(),HillRouteKey,OnLooseCourse())){
        const auto Spec=MortonRide::Read(bTestMode);
        F->SpringRate*=Spec.Front;
        R->SpringRate*=Spec.Rear;
        F->SuspensionDampingRatio*=Spec.FD;
        R->SuspensionDampingRatio*=Spec.RD;
        Vehicle->Handling.BarRate*=Spec.Bar;
        const auto Parts=MortonBalance::Settings();
        // Optional fixed center differential. Preserve the selected mode in every other setup.
        if(Parts.RearShare>0.f && DirtBalance==EDirtBalance::Loose)
            M->DifferentialSetup.FrontRearSplit=Parts.RearShare;
    }
    F->MaxBrakeTorque=FrontBrakeTorqueNm;
    R->MaxBrakeTorque=RearBrakeTorqueNm * (Road ? .80f : 1.f);
    if (FrontBiasPct>0) {
        // Split the same service brake capacity before ABS. The separate
        // rear handbrake circuit never participates in this adjustment.
        const float Total=F->MaxBrakeTorque+R->MaxBrakeTorque;
        F->MaxBrakeTorque=Total*FrontBiasPct*.01f;
        R->MaxBrakeTorque=Total-F->MaxBrakeTorque;
        Vehicle->Handling.Proportion=0;
    }
    F->SuspensionMaxRaise=R->SuspensionMaxRaise=SuspensionMaxRaiseCm;
    F->SuspensionMaxDrop=R->SuspensionMaxDrop=SuspensionMaxDropCm+
        (Compliant ? Vehicle->Handling.TenderCm : 0.f);
    F->FrictionForceMultiplier = TireGrip * (Race ? 1.68f : HillCourse ? 1.46f : 1.f);
    // Preserve surface friction and leave extra rear lateral reserve on lift.
    R->FrictionForceMultiplier = TireGrip * (Race ? 1.84f : HillCourse ? 1.615f : 1.f);
    const float FrontDemand=Motor ? Vehicle->Handling.StaticFrontN*3.1f : 10200.f;
    const float RearDemand=Motor ? Vehicle->Handling.StaticRearN*3.9f : Race ? 8600.f : 6100.f;
    ConfigureLateralSlip(F, TireGrip * FrontDemand, Road);
    ConfigureLateralSlip(R, TireGrip * RearDemand, Road);
    F->bABSEnabled = R->bABSEnabled = DriverAids.ABS != ECarAssist::Off;
    const bool AutoTC = DriverAids.Traction == ECarAssist::Auto;
    F->bTractionControlEnabled = AutoTC ? Road : DriverAids.Traction != ECarAssist::Off;
    R->bTractionControlEnabled = AutoTC ? Race : DriverAids.Traction != ECarAssist::Off;
    F->MaxSteerAngle=MaxSteeringDeg;
    M->CreatePhysicsState();
    // A marker may still have been waiting for its first physics step.
    const auto& NewReading=CastChecked<UCarMovement>(M)->PowerReading;
    if(PhysicsMarkerPending && NewReading && NewReading->PhysicsLog)
        NewReading->PhysicsLog->Marker.Store(PhysicsMarkerPending);
    // Chaos builds the solver from class defaults, then constructs separate
    // game-thread wheels. Keep tread speed, marks and wheel feedback in sync.
    if (Motor) for (int32 I=0; I<M->Wheels.Num(); ++I) {
        const auto* Config=M->WheelSetups[I].WheelClass.GetDefaultObject();
        auto* Wheel=M->Wheels[I].Get();
        Wheel->WheelRadius=Config->WheelRadius;
        Wheel->WheelWidth=Config->WheelWidth;
        Wheel->SuspensionMaxRaise=Config->SuspensionMaxRaise;
        Wheel->SuspensionMaxDrop=Config->SuspensionMaxDrop;
        Wheel->bABSEnabled=Config->bABSEnabled;
        Wheel->bTractionControlEnabled=Config->bTractionControlEnabled;
    }
    // Sweep the moving chassis through solid obstacles at stage speeds.
    GetMesh()->SetUseCCD(Road || OnRally());
    M->SetUseAutomaticGears(UseAuto);
    AxleScrub = FVector2f::ZeroVector;
    GetMesh()->SetAllBodiesNotifyRigidBodyCollision(true);
    if (TireEffects) TireEffects->ResetEffects();
    if (DrivingAudio)
    {

        DrivingAudio->ResetContacts();
    }
    M->SetTargetGear(bReverse?-1:1,true);
    M->SetHandbrakeInput(bSetupOpen);
    WheelHistory.Reset();
    ++SetupRevision;WriteSetupEvent();
}
void ACarPawn::SetControls(float T,float B,float S){Throttle=FMath::Clamp(T,0.f,1.f);Brake=FMath::Clamp(B,0.f,1.f);Steering=FMath::Clamp(S,-1.f,1.f);auto* M=Movement();M->SetThrottleInput(Throttle);M->SetBrakeInput(Brake);M->SetSteeringInput(Steering);}
void ACarPawn::ApplyDrivingPedals()
{
    if (bPedalReverse && AcceleratorPedal>.10f && BrakePedal<.05f && FMath::Abs(Movement()->GetForwardSpeed())<35.f) {
        bPedalReverse=bReverse=false;
        Movement()->SetTargetGear(1,true);
    }
    SetControls(bPedalReverse ? BrakePedal : AcceleratorPedal, bPedalReverse ? AcceleratorPedal : BrakePedal, Steering);
}
void ACarPawn::ThrottleInput(float V)
{
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Driving) return;
#endif
    if (bTestMode) return;
    AcceleratorPedal=V;
    if (IsAIDriving() || bSetupOpen || bBenchRunning) return;
    ApplyDrivingPedals();
}
void ACarPawn::BrakeInput(float V)
{
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Driving) return;
#endif
    if (bTestMode) return;
    const bool Pressed = BrakePedal<.10f && V>=.10f;
    BrakePedal=V;
    if (IsAIDriving() || bSetupOpen || bBenchRunning) return;
    // A fresh press at rest can back up. Holding the brake through a stop keeps it applied.
    if (Pressed && IsHumanDriving() && !bReverse && Movement()->GetUseAutoGears() &&
        AcceleratorPedal<.05f && FMath::Abs(Movement()->GetForwardSpeed())<35.f) {
        bPedalReverse=bReverse=true;
        Movement()->SetTargetGear(-1,true);
    }
    ApplyDrivingPedals();
}
void ACarPawn::SteeringInput(float Value)
{
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Driving) return;
#endif
    if (bTestMode || IsAIDriving() || bSetupOpen || bBenchRunning) return;
    const float SpeedKmh = FMath::Abs(Movement()->GetForwardSpeed()) * .036f;
    const float Fast = FMath::Clamp((SpeedKmh - 30.f) / 55.f, 0.f, 1.f);
    // Chaos squares the stick input. Give partial lock more response on road tires.
    const bool Road = HillCourse || UsesRaceCar();
    if (Road) Value += .26f * Value * (1.f - FMath::Abs(Value));
    // Keep parking and hairpin lock. Ease large inputs on the faster sections.
    const float FastTrim = Road ? .16f : .18f;
    SetControls(Throttle, Brake, Value * (1.f - FastTrim * Fast * FMath::Abs(Value)));
}
void ACarPawn::ResetCar(){
    FlightTime=LastFlight=0;
    bWasGrounded=false;
    if (HillCourse) HillCourse->RestoreEdgePosts();
    ResetAtStartTransform();
}
void ACarPawn::ResetAtStartTransform(){
    if (HillCourse) {
        Hill={};
        HillReference=HillBest;
        HillLookYaw=HillLookPitch=HillSpeedFov=0;
    }
    bPedalReverse=bReverse=false;
    LimitDriver={};TargetSpeedKmh=0;
    CancelBench();
    WaitForVehiclePhysics(GetWorld());
    FlushTelemetry();
    UCarCone::ResetCourse(GetWorld());
    SetControls(0,0,0);Movement()->ResetVehicleState();
    // ResetVehicleState rebuilds the Chaos transmission with its default mode.
    if (HillCourse) Movement()->SetUseAutomaticGears(!bHillSequential);
    bTrackDistanceValid=false;DistanceThisLap=0;CurrentLapTime=0;
    GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    SetActorTransform(StartTransform,false,nullptr,ETeleportType::TeleportPhysics);
    ApplySetup();
    ResetGhostAttempt(bOnCircuit);
}
void ACarPawn::Bounce(){
    if(bOnCircuit)ResetGhostAttempt(false);
    GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    SetActorLocation(GetActorLocation()+FVector(0,0,12),false,nullptr,ETeleportType::TeleportPhysics);
    GetMesh()->WakeAllRigidBodies();
}
void ACarPawn::ReverseToggle()
{
    if (!IsHumanDriving() || FMath::Abs(Movement()->GetForwardSpeed())>=100.f) return;
    bPedalReverse=false;
    bReverse=!bReverse;
    Movement()->SetTargetGear(bReverse ? -1 : 1,true);
    ApplyDrivingPedals();
}
void ACarPawn::HandbrakeOn(){if(!IsAIDriving()&&!bBenchRunning)Movement()->SetHandbrakeInput(true);}
void ACarPawn::HandbrakeOff(){if(!IsAIDriving()&&!bBenchRunning)Movement()->SetHandbrakeInput(bSetupOpen||bControllerHandbrakeHeld||bWheelHandbrakeHeld);}
void ACarPawn::CameraToggle()
{
    if (bSetupOpen) return;
    switch (DriveView)
    {
        case ECarDriveView::Chase: DriveView = ECarDriveView::Hood; break;
        case ECarDriveView::Hood: DriveView = ECarDriveView::Cockpit; break;
        case ECarDriveView::Cockpit: DriveView = ECarDriveView::Overhead; break;
        case ECarDriveView::Overhead: DriveView = ECarDriveView::Chase; break;
    }
    ApplyCameraView();
}

void ACarPawn::ApplyCameraView()
{
    const bool Hood = !bSetupOpen && DriveView == ECarDriveView::Hood;
    const bool Cockpit = !bSetupOpen && DriveView == ECarDriveView::Cockpit;
    const bool Attached = Hood || Cockpit;
    const bool Overhead = !bSetupOpen && DriveView == ECarDriveView::Overhead;
    const bool MountainChase = (HillCourse || OnLooseCourse()) && DriveView == ECarDriveView::Chase;
    const bool Chase = !bSetupOpen && DriveView == ECarDriveView::Chase;
    CameraBoom->bDoCollisionTest = MountainChase;
    CameraBoom->bEnableCameraLag = !bSetupOpen && !Attached;
    CameraBoom->CameraLagSpeed = Chase ? 18.f : 8.f;
    CameraBoom->CameraLagMaxDistance = Chase ? 24.f : 0.f;
    CameraBoom->bEnableCameraRotationLag = Chase;
    CameraBoom->CameraRotationLagSpeed = 13.f;
    CameraBoom->bInheritPitch = Attached;
    CameraBoom->bInheritRoll = Attached;
    CameraBoom->SocketOffset = bSetupOpen ? FVector(0,-80,0) : FVector::ZeroVector;
    CameraBoom->SetRelativeLocation(Cockpit ? DriverEye() : Hood ? FVector(65,0,139) : FVector(0,0,MountainChase ? 148 : Chase ? 130 : 110));
    CameraBoom->TargetArmLength = Attached ? 0.f : (MountainChase ? 625.f : Chase ? 600.f : 1100.f);
    CameraBoom->SetRelativeRotation(bSetupOpen ? FRotator(-18,145,0) : FRotator(Cockpit ? CockpitPitch : Hood ? -4 : Overhead ? -80 : MountainChase ? -13 : -14,0,0));
    Camera->SetRelativeRotation(FRotator::ZeroRotator);
    Camera->FieldOfView = Cockpit ? CockpitFov : Hood ? 84.f : MountainChase ? 84.f : 70.f;
    auto& Grade=Camera->PostProcessSettings;
    Grade.bOverride_ColorContrast=Grade.bOverride_ColorSaturation=OnLooseCourse();
    Grade.bOverride_ColorGain=Grade.bOverride_VignetteIntensity=OnLooseCourse();
    Grade.bOverride_MotionBlurAmount=OnLooseCourse();
    if (OnLooseCourse()) {
        Grade.ColorContrast=FVector4(1.f,1.f,1.f,1.085f);
        Grade.ColorSaturation=FVector4(1.f,1.f,1.f,.91f);
        Grade.ColorGain=FVector4(1.055f,1.01f,.955f,1.f);
        Grade.VignetteIntensity=.32f;
        Grade.MotionBlurAmount=.18f;
        if (Chase) {
            CameraBoom->TargetArmLength=710.f;
            CameraBoom->SetRelativeLocation(FVector(0,0,124));
            CameraBoom->SetRelativeRotation(FRotator(-10,0,0));
            CameraBoom->CameraRotationLagSpeed=10.f;
            Camera->FieldOfView=78.f;
        }
    }
}
void ACarPawn::SetupPlayerInputComponent(UInputComponent* I){
    Super::SetupPlayerInputComponent(I);
#if PLATFORM_WINDOWS
    I->BindKey(EKeys::F2,IE_Pressed,this,&ACarPawn::ToggleWheelPanel);
#endif
    I->BindAxis("Throttle",this,&ACarPawn::ThrottleInput);I->BindAxis("Brake",this,&ACarPawn::BrakeInput);I->BindAxis("Steer",this,&ACarPawn::SteeringInput);
    I->BindKey(EKeys::F5,IE_Pressed,this,&ACarPawn::DriveHillClimb);
    I->BindKey(EKeys::F1,IE_Pressed,this,&ACarPawn::DriveRally);
    I->BindKey(EKeys::Three,IE_Pressed,this,&ACarPawn::DriveDirtPad);
    I->BindKey(EKeys::Six,IE_Pressed,this,&ACarPawn::NextSurface);
    I->BindKey(EKeys::Seven,IE_Pressed,this,&ACarPawn::PreviousSurface);
    I->BindKey(EKeys::Eight,IE_Pressed,this,&ACarPawn::CycleSurfaceTire);
    I->BindKey(EKeys::Four,IE_Pressed,this,&ACarPawn::DriveWinterPad);
    I->BindKey(EKeys::Five,IE_Pressed,this,&ACarPawn::JumpStart);
    I->BindKey(EKeys::Insert,IE_Pressed,this,&ACarPawn::OpenSetups);
    I->BindKey(EKeys::PageUp,IE_Pressed,this,&ACarPawn::MarkTelemetry);
    I->BindKey(EKeys::PageDown,IE_Pressed,this,&ACarPawn::ReviewTelemetry);
    I->BindKey(EKeys::Escape,IE_Pressed,this,&ACarPawn::OpenTracks);
    I->BindKey(EKeys::Slash,IE_Pressed,this,&ACarPawn::OpenControls);
    I->BindKey(EKeys::F3,IE_Pressed,this,&ACarPawn::RecoverHillClimb);
    I->BindAction("LapGhost",IE_Pressed,this,&ACarPawn::HillPracticeOrGhost);
    I->BindAxis("GearStick",this,&ACarPawn::GearStickInput);
    I->BindAction("ShiftUp",IE_Pressed,this,&ACarPawn::ShiftUp);
    I->BindAction("ShiftDown",IE_Pressed,this,&ACarPawn::ShiftDown);
    I->BindAction("AutoShift",IE_Pressed,this,&ACarPawn::ToggleTransmission);
    I->BindKey(EKeys::F8,IE_Pressed,this,&ACarPawn::StartSkidComparison);
    I->BindKey(EKeys::F9,IE_Pressed,this,&ACarPawn::StartWheelReplay);
    I->BindKey(EKeys::F7,IE_Pressed,this,&ACarPawn::StartSpringComparison);
    I->BindAction("Walkthrough",IE_Pressed,this,&ACarPawn::StartTour);
    I->BindAction("WheelTelemetry",IE_Pressed,this,&ACarPawn::ToggleWheelTelemetry);
    I->BindAction("Reset",IE_Pressed,this,&ACarPawn::ResetCar);I->BindAction("Bounce",IE_Pressed,this,&ACarPawn::RequestBounce);I->BindAction("Camera",IE_Pressed,this,&ACarPawn::CameraToggle);
    I->BindAction("Cockpit",IE_Pressed,this,&ACarPawn::ToggleCockpit);
    I->BindAction("ControllerRightStick",IE_Pressed,this,&ACarPawn::ControllerRightStick);
    I->BindAction("Reverse",IE_Pressed,this,&ACarPawn::ReverseToggle);I->BindAction("HandbrakeOn",IE_Pressed,this,&ACarPawn::HandbrakeOn);I->BindAction("HandbrakeOn",IE_Released,this,&ACarPawn::HandbrakeOff);
    I->BindAction("DriveTrack",IE_Pressed,this,&ACarPawn::DriveTrack);
    I->BindAction("DrivePad",IE_Pressed,this,&ACarPawn::DrivePad);
    I->BindAction("LimitDriver",IE_Pressed,this,&ACarPawn::ToggleLimitDriver);
    I->BindAction("AIDriver",IE_Pressed,this,&ACarPawn::ToggleAI);
    I->BindAction("SaveSetup",IE_Pressed,this,&ACarPawn::SaveSetup);
    I->BindAction("LoadSetup",IE_Pressed,this,&ACarPawn::LoadSetup);
    I->BindAction("NextSlot",IE_Pressed,this,&ACarPawn::NextSetupSlot);
    I->BindAction("ExportDesign",IE_Pressed,this,&ACarPawn::ExportDesignRequest);
    I->BindAction("RestoreBaseline",IE_Pressed,this,&ACarPawn::RestoreBaseline);
    I->BindAction("StandardTest",IE_Pressed,this,&ACarPawn::StartBench);
    I->BindAction("BumpTest",IE_Pressed,this,&ACarPawn::StartBumpTest);
    I->BindAction("SmoothTest",IE_Pressed,this,&ACarPawn::StartSmoothBumpTest);
    I->BindAction("SkidpadTest",IE_Pressed,this,&ACarPawn::StartSkidpadTest);
    I->BindAction("SkidpadOppositeTest",IE_Pressed,this,&ACarPawn::StartSkidpadOppositeTest);
    I->BindAction("ExperimentHistory",IE_Pressed,this,&ACarPawn::ToggleBenchHistory);
    I->BindAction("PinExperiment",IE_Pressed,this,&ACarPawn::PinBenchReference);
    I->BindAction("ExperimentFilter",IE_Pressed,this,&ACarPawn::ToggleBenchHistoryFilter);
    I->BindAction("LoadExperimentSetup",IE_Pressed,this,&ACarPawn::LoadSelectedBenchSetup);
    I->BindAction("ExperimentTrace",IE_Pressed,this,&ACarPawn::ToggleBenchTrace);
    I->BindAction("TraceRaw",IE_Pressed,this,&ACarPawn::ToggleTraceRaw);
    I->BindAction("TracePeak",IE_Pressed,this,&ACarPawn::TracePeak);
    I->BindAction("TraceFineLess",IE_Pressed,this,&ACarPawn::TraceFineLess);
    I->BindAction("TraceFineMore",IE_Pressed,this,&ACarPawn::TraceFineMore);
    I->BindAction("ControllerAccept",IE_Pressed,this,&ACarPawn::ControllerAccept);
    I->BindAction("ControllerAccept",IE_Released,this,&ACarPawn::ControllerRelease);
    I->BindAction("ControllerBack",IE_Pressed,this,&ACarPawn::ControllerBack);
    I->BindAction("ControllerTop",IE_Pressed,this,&ACarPawn::ControllerTop);
    I->BindAction("ControllerGarage",IE_Pressed,this,&ACarPawn::ControllerGarage);
    I->BindAction("ControllerHistory",IE_Pressed,this,&ACarPawn::ControllerHistory);
    I->BindAction("ControllerMenuPrevious",IE_Pressed,this,&ACarPawn::ControllerMenuPrevious);
    I->BindAction("ControllerMenuNext",IE_Pressed,this,&ACarPawn::ControllerMenuNext);
    I->BindAction("ControllerUp",IE_Pressed,this,&ACarPawn::ControllerUp);
    I->BindAction("ControllerDown",IE_Pressed,this,&ACarPawn::ControllerDown);
    // Rate-limit held adjustments because changing a physical field resets the car.
    // Leave toggles, bias auto-wrap, audio writes and history navigation single-step.
    auto RepeatSetup=[this,I](FName Action,int32 Direction){
        FInputActionBinding Binding(Action,IE_Repeat);
        Binding.ActionDelegate.GetDelegateForManualSet().BindWeakLambda(this,
            [this,Direction,Next=0.0]() mutable {
                if(!bSetupOpen || bHistoryOpen || bControllerMenuOpen || QuickPage!=EQuickPage::Closed ||
                    SetupRow<0 || SetupRow>=BiasRow)return;
                const double Now=FPlatformTime::Seconds();
                if(Now<Next)return;
                Next=Now+.15;
                AdjustSetup(Direction);
            });
        I->AddActionBinding(MoveTemp(Binding));
    };
    RepeatSetup(TEXT("SetupLess"),-1);
    RepeatSetup(TEXT("SetupMore"),1);
    RepeatSetup(TEXT("ControllerLeft"),-1);
    RepeatSetup(TEXT("ControllerRight"),1);
    I->BindAction("ControllerLeft",IE_Pressed,this,&ACarPawn::ControllerLeft);
    I->BindAction("ControllerRight",IE_Pressed,this,&ACarPawn::ControllerRight);
    I->BindAction("Setup",IE_Pressed,this,&ACarPawn::SetupToggle);I->BindAction("SetupUp",IE_Pressed,this,&ACarPawn::SetupUp);I->BindAction("SetupDown",IE_Pressed,this,&ACarPawn::SetupDown);I->BindAction("SetupLess",IE_Pressed,this,&ACarPawn::SetupLess);I->BindAction("SetupMore",IE_Pressed,this,&ACarPawn::SetupMore);
}
void ACarPawn::Tick(float D){
    Super::Tick(D);auto* M=Movement();
    if(bSetupOpen){SetControls(0,1,0);M->SetHandbrakeInput(true);}
    if(bHillRequested && GetController()){bHillRequested=false;DriveHillClimb();}
    if (FCarHillFilm::Enabled()) { if (GetController()) FCarHillFilm::Tick(*this); return; }
#if PLATFORM_WINDOWS
    if (WinWheel && !bTestMode) WinWheel->Tick(*this,IsHumanDriving());
#endif
    if(bWheelFilmRequested && GetController() && GetWorld()->GetTimeSeconds()>1.f){bWheelFilmRequested=false;StartWheelReplay();}
    if(bSpringFilmRequested && GetController() && GetWorld()->GetTimeSeconds()>1.f){bSpringFilmRequested=false;StartSpringComparison();}
    if (bTourRequested && GetController() && GetWorld()->GetTimeSeconds() > 1.f) { bTourRequested = false; StartTour(); }
    if (Tour.Active) UpdateTour(D);
    UpdateTrackDriver(D);
    if (bDirtPad && DirtSite) {
        auto* Vehicle=Movement();
        bool Grounded=false;
        for(int I=0;I<Vehicle->Wheels.Num();++I) Grounded|=Vehicle->GetWheelState(I).bInContact;
        if(Grounded) {
            // A short rebound must not replace the main jump on the HUD.
            if(FlightTime>.1f)LastFlight=FMath::Max(LastFlight,FlightTime);
            FlightTime=0;
            bWasGrounded=true;
        } else if(bWasGrounded)FlightTime+=D;
        const FVector P=GetActorLocation()-DirtSite->GetActorLocation();
        if (FMath::Abs(P.X)>24800 || FMath::Abs(P.Y)>19800 || P.Z < -200) ResetCar();
    }
    if (OnLooseCourse() && DriveView==ECarDriveView::Chase) {
        // Bias the view toward travel during a slide so the driver can see
        // the exit. Keep the horizon stable and ignore reverse and low speed.
        const FVector V=GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
        const float Blend=FMath::SmoothStep(300.f,1050.f,float(V.X));
        const float Yaw=Blend*FMath::Clamp(float(V.Rotation().Yaw)*.58f,-17.f,17.f);
        const float Pitch=-10.f+Blend*FMath::Clamp(float(GetVelocity().Rotation().Pitch)*.55f,-4.f,4.f);
        CameraBoom->SetRelativeRotation(FMath::RInterpTo(CameraBoom->GetRelativeRotation(),FRotator(Pitch,Yaw,0),D,7.f));
        const float Pace=FMath::SmoothStep(500.f,3300.f,float(V.X));
        Camera->FieldOfView=FMath::FInterpTo(Camera->FieldOfView,78.f+10.f*Pace,D,3.5f);
    }
    const bool WasFinished=Hill.Finished;
    UpdateHillClimb(D);
    const bool CrossedFinish=Hill.Finished && !WasFinished;
    UpdateBench(D);
    if(Study.Active())UpdateSetupStudy(D);
    if(!ReplayBody)PoseDriver(RoadWheelAngle());
    UpdateWheelHistory();
    const bool Braking=!bSetupOpen && (Brake>.025f || (OnLooseCourse() && M->GetHandbrakeInput()));
    if(Braking!=bBrakeLightsOn && BrakeLampSlot!=INDEX_NONE && RunningLampSlot!=INDEX_NONE){
        bBrakeLightsOn=Braking;
        Exterior->SetMaterial(BrakeLampSlot,Braking?Exterior->GetMaterial(RunningLampSlot):Exterior->GetStaticMesh()->GetMaterial(BrakeLampSlot));
    }
    const bool Reversing=!bSetupOpen && M->GetCurrentGear()<0;
    if(Reversing!=bReverseLightsOn && ReverseLampSlot!=INDEX_NONE && WhiteLampSlot!=INDEX_NONE){
        bReverseLightsOn=Reversing;
        Exterior->SetMaterial(ReverseLampSlot,Reversing?Exterior->GetMaterial(WhiteLampSlot):Exterior->GetStaticMesh()->GetMaterial(ReverseLampSlot));
    }
    if(SpringComparison.Active && !SpringComparison.Finished)UpdateSpringComparison(D);
    UpdateGripFeedback(D);
    const uint8 LooseWheels = !bSetupOpen && (TireEffects || DrivingAudio) ? UCarTireEffects::LooseWheelMask(*this) : 0;
    if (TireEffects && !bSetupOpen && Study.Phase!=FSetupStudy::EPhase::Playback)
        TireEffects->Update(*this,D,LooseWheels);
    if (DrivingAudio)
        DrivingAudio->UpdateVehicle(*M, bSetupOpen, D, EngineVolume * .01f, TireVolume * .01f, LooseWheels);
    static const bool RideTrace=FParse::Param(FCommandLine::Get(),TEXT("HillRideTrace"));
    const auto& LogOwner=CastChecked<UCarMovement>(M)->PowerReading;
    if(LogOwner && LogOwner->PhysicsLog) {
        auto& Pro=*LogOwner->PhysicsLog;
        // Finish the previous batch with its own venue and lap, even if a
        // menu action just changed the car or crossed a timing line.
        Pro.Drain(*this,false);
        Pro.Venue=TelemetryVenue();
        Pro.Revision=SetupRevision;
        Pro.Lap=CompletedLaps;
        Pro.Recoveries=Hill.Recoveries;
        Pro.Race=UsesRaceCar();
        Pro.Enabled.Store(bLogEveryFrame && !bSetupOpen);
    }
    if(bLogWriteFailed || !PhysicsFile.Pending.empty())RetryTelemetry();
    LogAccumulator+=D;
    if((LogAccumulator>=.05 || CrossedFinish || bLogEveryFrame || bLogMarkPending ||
        bLastLogLever!=M->GetHandbrakeInput() || (bTestMode && RideTrace)) && M->Wheels.Num()==4){
        // Emit one real observation after a hitch and retain its phase within the 20 Hz clock.
        LogAccumulator=FMath::Fmod(LogAccumulator,.05);
        FVector P=GetActorLocation()/100;FRotator R=GetActorRotation();
        Telemetry.Appendf(TEXT("%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f"),GetWorld()->GetTimeSeconds(),P.X,P.Y,P.Z,M->GetForwardSpeed()/100,R.Roll,R.Pitch,R.Yaw,Throttle,Brake,Steering);
        for(int i=0;i<4;++i)Telemetry.Appendf(TEXT(",%.3f"),M->GetWheelState(i).SpringForce/100);
        for(int i=0;i<4;++i)Telemetry.Appendf(TEXT(",%.3f"),M->GetSuspensionOffset(i));
        FCarCornerReading WheelSamples[4];
        for (int I=0; I<4; ++I) WheelSamples[I]=ReadCorner(I);
        const float FrontSlip=UsesRaceCar() ? FMath::Max(WheelSamples[0].SlipDeg,WheelSamples[1].SlipDeg) : LimitDriver.FrontSlipDeg;
        const float RearSlip=UsesRaceCar() ? FMath::Max(WheelSamples[2].SlipDeg,WheelSamples[3].SlipDeg) : LimitDriver.RearSlipDeg;
        Telemetry.Appendf(TEXT(",%d,%d,%d,%.2f,%.3f,%d,%.3f,%.3f,%.3f,%d"),SetupRevision,IsAIDriving()?1:0,CompletedLaps,TargetSpeedKmh,CrossTrackErrorM,CircuitDriver==ECarCircuitDriver::Limit,FrontSlip,RearSlip,LimitDriver.PaceScale,LimitDriver.IsBackingOff());
        for(int32 Wheel=0; Wheel<4; ++Wheel)
            Telemetry.Appendf(TEXT(",%.3f"),WheelSamples[Wheel].LoadN);
        const FVector Velocity=GetVelocity()*.01;
        double HillOffsetM=0., VerticalCurvature=0.;
        if (HillCourse) {
            const double S=Hill.DistanceM;
            if (S>=12. && S<=HillCourse->DistanceM-12. && !Hill.OffRoad)
                VerticalCurvature=(HillCourse->At(S+12.).Z+HillCourse->At(S-12.).Z-2.*HillCourse->At(S).Z)*.01/144.;
            const FVector Here=HillCourse->GetActorTransform().InverseTransformPosition(GetActorLocation());
            const FVector Along=(HillCourse->At(Hill.DistanceM+2.)-HillCourse->At(Hill.DistanceM-2.)).GetSafeNormal2D();
            HillOffsetM=FVector::CrossProduct(Along,Here-HillCourse->At(Hill.DistanceM)).Z*.01;
        }
        const auto& Handling=CastChecked<UCarMovement>(M)->Handling;
        const float Q=UsesRaceCar() ? Midnight2026::DynamicPressure(P.Z,M->GetForwardSpeed()*.01f) : 0.f;
        Telemetry.Appendf(TEXT(",%s,%.4f,%.3f,%d,%d,%d,%d,%d,%.1f,%.4f,%.4f,%.4f,%.1f,%.1f,%.3f,%d,%d,%d,%d,%.5f,%.8f"),
            UsesRaceCar() ? RoadCars::Key(RoadCar) : HillCourse ? TEXT("hill_lab") : TEXT("facility"),
            Hill.Started ? Hill.Time : -1.,Hill.DistanceM,Hill.PracticeGate,Hill.Recoveries,
            int32(Hill.OffRoad),int32(Hill.Finished),M->GetCurrentGear(),M->GetEngineRotationSpeed(),
            Velocity.X,Velocity.Y,Velocity.Z,Q*Handling.LiftArea,
            UsesRaceCar() ? Q*Handling.DragArea : 0.f,HillOffsetM,
            int32(WheelSamples[0].InContact),int32(WheelSamples[1].InContact),
            int32(WheelSamples[2].InContact),int32(WheelSamples[3].InContact),GetMesh()->GetPhysicsLinearVelocity().Z*.01,VerticalCurvature);
        for (int I=0; I<4; ++I) Telemetry.Appendf(TEXT(",%.2f"),M->GetWheelState(I).BrakeTorque);
        for (int I=0; I<4; ++I) Telemetry.Appendf(TEXT(",%d"),int32(M->GetWheelState(I).bABSActivated));
        for (int I=0; I<4; ++I) Telemetry.Appendf(TEXT(",%.3f"),M->GetWheelState(I).DriveTorque);
        for (int I=0; I<4; ++I) Telemetry.Appendf(TEXT(",%.4f"),M->GetWheelState(I).SlipMagnitude*.01f);
        const auto& Reading=CastChecked<UCarMovement>(M)->PowerReading;
        const FVector2f Power=Reading ? Reading->Read() : FVector2f::ZeroVector;
        const auto& Output=M->PhysicsVehicleOutput();
        Telemetry.Appendf(TEXT(",%.4f,%.4f,%.2f,%d"),Power.X,Power.Y,
            Output ? Output->EngineTorque : 0.f,Output ? Output->TargetGear : 0);
        AppendDrivingChannels();
        if(CrossedFinish || bLogMarkPending || Telemetry.Len()>64000)FlushTelemetry();
        bLogMarkPending=false;
    }
    if(bShowForces&&!HillCourse&&!OnLooseCourse()&&!bTestMode&&!Tour.Active&&!SpringComparison.Active){
        DrawDebugSphere(GetWorld(),GetMesh()->GetCenterOfMass(),8,12,FColor(255,185,60),false,-1,0,1);
        for(int i=0;i<M->Wheels.Num();++i){const auto& S=M->GetWheelState(i);if(S.bInContact)DrawDebugDirectionalArrow(GetWorld(),S.ContactPoint,S.ContactPoint+FVector(0,0,S.SpringForce/5000),8,FColor(50,220,175),false,-1,0,1.5);}
    }
}
void ACarPawn::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
    bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);

    if (MyComp == GetMesh() && !bSetupOpen && !TelemetryPath.IsEmpty() && Other != this)
    {
        FString ObjectId = GetNameSafe(Other) + FString(TEXT("/")) + GetNameSafe(OtherComp);
        if (Hit.Item >= 0) ObjectId.Appendf(TEXT("#%d"), Hit.Item);
        for (TCHAR& Ch : ObjectId)
            if (!FChar::IsAlnum(Ch) && !FString(TEXT("_-/#.")).Contains(FString::Chr(Ch))) Ch = '_';
        const FVector PointM = GetActorTransform().InverseTransformPosition(HitLocation)*.01;
        const FString Entry = FString::Printf(TEXT("%s|%.3f|%.2f|%.2f|%.2f|%.4f;"),
            *ObjectId, NormalImpulse.Size()*.01, PointM.X, PointM.Y, PointM.Z,
            double(GetWorld()->GetTimeSeconds()));
        DrivingHits += Entry;
        if (bLogEveryFrame) PhysicsHits += Entry;
    }
    if (DrivingAudio && MyComp == GetMesh() && !bSetupOpen)
        DrivingAudio->ChassisImpact(NormalImpulse.Size() / VehicleMassKg);
}
void ACarPawn::RecordControlChange(){
    if(TelemetryPath.IsEmpty() || bSetupOpen)return;
    ++SetupRevision;
    WriteSetupEvent();
}
void ACarPawn::WriteSetupEvent(){
    if(TelemetryPath.IsEmpty())return;
    LogLastTime=-1.; DrivingHits.Reset(); PhysicsHits.Reset();
    LogDistanceM=0.;
    FlushTelemetry();
    auto Event=MakeShared<FJsonObject>();Event->SetNumberField(TEXT("simulation_time_s"),GetWorld()?GetWorld()->GetTimeSeconds():0);
    Event->SetNumberField(TEXT("setup_revision"),SetupRevision);Event->SetObjectField(TEXT("setup"),SetupJson());
    Event->SetNumberField(TEXT("telemetry_schema"),2);
    Event->SetStringField(TEXT("session"),FPaths::GetBaseFilename(TelemetryPath));
    FString SimVersion;
    if(GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),TEXT("ProjectVersion"),SimVersion,GGameIni))
        Event->SetStringField(TEXT("sim_version"),SimVersion);
    Event->SetStringField(TEXT("engine_version"),FEngineVersion::Current().ToString());
    auto Controls=MakeShared<FJsonObject>();
    Controls->SetBoolField(TEXT("hill_sequential"),bHillSequential);
    Controls->SetNumberField(TEXT("handbrake_level"),CastChecked<UCarMovement>(Movement())->RallyBrakeLevel);
#if PLATFORM_WINDOWS
    if(WinWheel){
        Controls->SetBoolField(TEXT("wheel_enabled"),WinWheel->Enabled);
        if(WinWheel->Enabled)
            Controls->SetObjectField(TEXT("wheel_profile"),WinWheel->Saved.ToJson());
    }
#endif
    Event->SetObjectField(TEXT("controls"),Controls);
    Event->SetStringField(TEXT("venue"),TelemetryVenue());
    if(OnRally())Event->SetBoolField(TEXT("road_wear"),bRoadWear);
    if(HillCourse)Event->SetStringField(TEXT("route"),HillRouteKey);
    Event->SetStringField(TEXT("active_car"),UsesRaceCar()?SelectedCarName():TEXT("Lab"));
    Event->SetNumberField(TEXT("effective_front_brake_nm"),GetDefault<UCarFrontWheel>()->MaxBrakeTorque);
    Event->SetNumberField(TEXT("effective_rear_brake_nm"),GetDefault<UCarRearWheel>()->MaxBrakeTorque);
    Event->SetNumberField(TEXT("nominal_rear_share"),Movement()->DifferentialSetup.FrontRearSplit);
    Event->SetStringField(TEXT("wheel_contact_model"),UCarMovement::ContactModelName());
    CastChecked<UCarMovement>(Movement())->WriteDamperConditions(*Event);
    if (UsesRaceCar()) {
        Event->SetStringField(TEXT("hill_profile"),RoadCars::Key(RoadCar));
        Event->SetNumberField(TEXT("peak_torque_nm"),Movement()->EngineSetup.MaxTorque);
        Event->SetNumberField(TEXT("redline_rpm"),Movement()->EngineSetup.MaxRPM);
        const auto& H=CastChecked<UCarMovement>(Movement())->Handling;
        Event->SetBoolField(TEXT("road_shifts"),H.RoadShifts);
        Event->SetBoolField(TEXT("turbo_response"),H.Response);
        Event->SetNumberField(TEXT("first_downshift_rpm"),Movement()->TransmissionSetup.ChangeDownRPM);
        Event->SetNumberField(TEXT("pedal_at_45pct"),RoadCars::Motor(RoadCar) ? RoadCars::Motor(RoadCar)->PedalMid : H.Response ? H.PedalMid : .51f);
        Event->SetNumberField(TEXT("coupling_time_s"),H.CouplingSeconds);
        Event->SetNumberField(TEXT("front_transfer_Nm"),H.FrontLockNm);
        Event->SetNumberField(TEXT("rear_transfer_Nm"),H.RearLockNm);
        Event->SetNumberField(TEXT("center_transfer_Nm"),H.CenterLockNm);
        Event->SetBoolField(TEXT("tread_sampling"),H.Footprint);
        Event->SetNumberField(TEXT("front_bar_n_m"),H.BarRate);
        Event->SetNumberField(TEXT("front_brake_gain"),H.FrontBrakeGain);
        Event->SetNumberField(TEXT("brake_proportion"),H.Proportion);
        Event->SetNumberField(TEXT("bias_start_input"),H.BiasStart);
        Event->SetNumberField(TEXT("bias_full_input"),H.BiasFull);
        Event->SetBoolField(TEXT("compliant_suspension"),H.Compliant);
        if (H.Compliant) {
            Event->SetNumberField(TEXT("extra_droop_cm"),H.TenderCm);
            Event->SetNumberField(TEXT("spring_transition_cm"),H.TransitionCm);
            Event->SetNumberField(TEXT("damper_knee_m_s"),H.KneeMS);
            Event->SetNumberField(TEXT("bump_slope"),H.BumpSlope);
            Event->SetNumberField(TEXT("extension_slope"),H.ExtensionSlope);
            Event->SetNumberField(TEXT("rear_rate_scale"),H.RearRateScale);
            if(MortonRide::Active(OnRally(),HillRouteKey,OnLooseCourse())){
                auto Spec=MortonRide::Read(bTestMode);
                const auto Parts=MortonBalance::Settings();
                Event->SetNumberField(TEXT("compression_scale_front"),Parts.FrontBump);
                Event->SetNumberField(TEXT("compression_scale_rear"),Parts.RearBump);
                Event->SetNumberField(TEXT("extension_scale_front"),Parts.FrontRebound);
                Event->SetNumberField(TEXT("extension_scale_rear"),Parts.RearRebound);
                Event->SetNumberField(TEXT("wheel_rate_front_n_m"),FrontSpringRate*Spec.Front);
                Event->SetNumberField(TEXT("wheel_rate_rear_n_m"),RearSpringRate*H.RearRateScale*Spec.Rear);
                Event->SetNumberField(TEXT("damping_front_ratio"),FrontDampingRatio*Spec.FD);
                Event->SetNumberField(TEXT("damping_rear_ratio"),RearDampingRatio*Spec.RD);
            }
        }
        Event->SetNumberField(TEXT("grip_scale"),H.GripScale);
        Event->SetNumberField(TEXT("load_exponent"),H.LoadExponent);
        Event->SetNumberField(TEXT("lateral_load_slope"),H.LoadSlope);
        Event->SetNumberField(TEXT("corner_load_relief"),H.CornerLoadRelief);
        Event->SetNumberField(TEXT("rear_slow_slope"),H.RearSlowSlope);
        Event->SetNumberField(TEXT("rolling_drive_gain"),H.RollingDriveGain);
        Event->SetNumberField(TEXT("drag_area_m2"),H.DragArea);
        Event->SetNumberField(TEXT("downforce_area_m2"),H.LiftArea);
        Event->SetNumberField(TEXT("front_aero_fraction"),H.FrontAero);
        const auto& Box=Movement()->TransmissionSetup;
        TArray<TSharedPtr<FJsonValue>> Ratios;
        for (float Ratio:Box.ForwardGearRatios)
            Ratios.Add(MakeShared<FJsonValueNumber>(Ratio*Box.FinalRatio));
        Event->SetArrayField(TEXT("overall_ratios"),Ratios);
    }
    FString Data;auto Writer=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Data);FJsonSerializer::Serialize(Event,Writer);
    QueueTelemetry(SetupFile,Data+TEXT("\n"));
    RetryTelemetry();
}
void ACarPawn::FlushTelemetry(bool Force){
    const auto& Reading=CastChecked<UCarMovement>(Movement())->PowerReading;
    if(Reading && Reading->PhysicsLog)Reading->PhysicsLog->Drain(*this,true);
    if(TelemetryPath.IsEmpty())return;
    if(!Telemetry.IsEmpty()) {
        QueueTelemetry(DriverFile,Telemetry);
        Telemetry.Reset();
    }
    RetryTelemetry(Force);
}
void ACarPawn::EndPlay(const EEndPlayReason::Type R){
    CloseQuickMenu();
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Panel && WheelMenuInput && GetController())
        if (auto* PC=Cast<APlayerController>(GetController())) PC->PopInputComponent(WheelMenuInput);
    WinWheel.Reset();
#endif
    if(HillCourse)LeaveHillClimb();if(bBenchRunning)FinishBench(false,TEXT("Session ended before the experiment completed"));RestoreExperimentClock();RestoreSmoothSpatialStudy();
    WaitForVehiclePhysics(GetWorld());
    // One final attempt per file, without sleeps or a retry loop.
    FlushTelemetry(true);
    if(bLogWriteFailed || bLogDataLost || LogMarkerPending())
        UE_LOG(LogTemp,Error,TEXT("Incomplete telemetry. Unconfirmed bytes driver=%llu physics=%llu setup=%llu, rejected bytes=%llu, pending marker=%d, prior overflow=%d"),
            uint64(DriverFile.Pending.size()),uint64(PhysicsFile.Pending.size()),uint64(SetupFile.Pending.size()),
            uint64(DriverFile.RejectedBytes+PhysicsFile.RejectedBytes+SetupFile.RejectedBytes),
            LogMarkerPending()?LogMarker:0,int32(bLogDataLost));
    Super::EndPlay(R);
}

UPhysicsAsset* UCarAssetTools::BuildChassisPhysics(USkeletalMesh* Mesh){
#if WITH_EDITOR
    if(!Mesh)return nullptr;
    if(!Mesh->GetSkeleton()){
        UPackage* SkeletonPackage=CreatePackage(TEXT("/Game/VehicleLab/SKEL_Midnight"));
        auto* Skeleton=NewObject<USkeleton>(SkeletonPackage,TEXT("SKEL_Midnight"),RF_Public|RF_Standalone);
        Skeleton->MergeAllBonesToBoneTree(Mesh);Mesh->SetSkeleton(Skeleton);
        FAssetRegistryModule::AssetCreated(Skeleton);Skeleton->MarkPackageDirty();
    }
    const FString Path=TEXT("/Game/VehicleLab/PA_Midnight");
    UPackage* Package=CreatePackage(*Path);
    UPhysicsAsset* PA=FindObject<UPhysicsAsset>(Package,TEXT("PA_Midnight"));
    if(!PA){PA=NewObject<UPhysicsAsset>(Package,TEXT("PA_Midnight"),RF_Public|RF_Standalone);FAssetRegistryModule::AssetCreated(PA);}
    PA->SkeletalBodySetups.Empty();PA->ConstraintSetup.Empty();
    USkeletalBodySetup* Body=NewObject<USkeletalBodySetup>(PA,NAME_None,RF_Transactional);
    Body->BoneName=TEXT("root");Body->PhysicsType=EPhysicsType::PhysType_Default;
    FKBoxElem Box;Box.Center=FVector(0,0,55);Box.X=370;Box.Y=150;Box.Z=55;
    Body->AggGeom.BoxElems.Add(Box);Body->CollisionTraceFlag=CTF_UseSimpleAsComplex;
    Body->DefaultInstance.SetCollisionProfileName(TEXT("Vehicle"));
    Body->CreatePhysicsMeshes();PA->SkeletalBodySetups.Add(Body);
    PA->UpdateBodySetupIndexMap();PA->UpdateBoundsBodiesArray();
    Mesh->SetPhysicsAsset(PA);PA->MarkPackageDirty();Mesh->MarkPackageDirty();
    return PA;
#else
    return nullptr;
#endif
}
FString UCarAssetTools::DescribeRig(USkeletalMesh* Mesh){
    if(!Mesh)return TEXT("{}");
    TSharedPtr<FJsonObject> Root=MakeShared<FJsonObject>();TArray<TSharedPtr<FJsonValue>> Records;
    const auto& Ref=Mesh->GetRefSkeleton();const auto& Pose=Ref.GetRefBonePose();
    TArray<FTransform> ComponentPose;
    for(int i=0;i<Ref.GetNum();++i){const int Parent=Ref.GetParentIndex(i);ComponentPose.Add(Parent==INDEX_NONE?Pose[i]:Pose[i]*ComponentPose[Parent]);auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("name"),Ref.GetBoneName(i).ToString());FVector P=ComponentPose[i].GetLocation();O->SetArrayField(TEXT("position_cm"),{MakeShared<FJsonValueNumber>(P.X),MakeShared<FJsonValueNumber>(P.Y),MakeShared<FJsonValueNumber>(P.Z)});O->SetStringField(TEXT("rotation"),ComponentPose[i].Rotator().ToString());Records.Add(MakeShared<FJsonValueObject>(O));}
    Root->SetArrayField(TEXT("bones"),Records);FVector Extent=Mesh->GetBounds().BoxExtent*2;
    Root->SetArrayField(TEXT("dimensions_cm"),{MakeShared<FJsonValueNumber>(Extent.X),MakeShared<FJsonValueNumber>(Extent.Y),MakeShared<FJsonValueNumber>(Extent.Z)});
    FString Result;auto Writer=TJsonWriterFactory<>::Create(&Result);FJsonSerializer::Serialize(Root.ToSharedRef(),Writer);return Result;
}
