#pragma once
#include "CoreMinimal.h"
#include "WheeledVehiclePawn.h"
#include "ChaosVehicleWheel.h"
#include "VehicleAnimationInstance.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CarBench.h"
#include "CarHUDCache.h"
#include "CarTour.h"
#include "CarSpringComparison.h"
#include "CarTrace.h"
#include "CarSetupStudies.h"
#include "CarLapGhost.h"
#include "CarHillClimb.h"
#include "CarDriverAids.h"
#include "CarTires.h"
#include "RoadCars.h"
#include "CarLab.generated.h"

UCLASS() class CARSIM_API UCarFrontWheel : public UChaosVehicleWheel {
    GENERATED_BODY()
public: UCarFrontWheel();
};
UCLASS() class CARSIM_API UCarRearWheel : public UChaosVehicleWheel {
    GENERATED_BODY()
public: UCarRearWheel();
};

// Native animation keeps the wheel hub, steering knuckle, and spinning wheel
// separate. Physics remains owned entirely by Chaos Vehicles.
struct FCarAnimProxy : public FVehicleAnimationInstanceProxy {
    FCarAnimProxy()=default;
    explicit FCarAnimProxy(UAnimInstance* Instance):FVehicleAnimationInstanceProxy(Instance){}
    virtual bool Evaluate(FPoseContext& Output) override;
};
UCLASS(Transient) class CARSIM_API UCarAnimInstance : public UVehicleAnimationInstance {
    GENERATED_BODY()
protected:
    virtual void NativeInitializeAnimation() override;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return &Proxy; }
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy*) override {}
    FCarAnimProxy Proxy;
};

enum class ECarCircuitDriver { Human, Test, Limit };

enum class ELimitResponse { Push, FrontSlip, RearSlip, Wheelspin, ContactLoss, Rejoin };

struct FLimitDriverState {
    TArray<float> CurvaturePerM;
    TSharedPtr<struct FCarSteeringMap> SteeringMap;
    float WheelbaseM = 2.675f;
    float PaceScale = .88f;
    float SteeringTrim = 0;
    float FrontSlipDeg = 0, RearSlipDeg = 0;
    ELimitResponse Response = ELimitResponse::Push;
    bool IsBackingOff() const { return Response != ELimitResponse::Push; }
    const TCHAR* StatusText(float Brake) const;
};

enum class ECarDriveView { Chase, Hood, Cockpit, Overhead };

struct FCarCornerReading {
    bool Valid = false, InContact = false;
    float LoadN = 0, CompressionCm = 0, TravelUsed = 0, SlipDeg = 0;
};

struct FWheelHistorySample {
    double Time = 0;
    FCarCornerReading Corners[4];
};

UCLASS(Config=Game) class CARSIM_API ACarPawn : public AWheeledVehiclePawn {
    GENERATED_BODY()
public:
    ACarPawn(const FObjectInitializer& ObjectInitializer);
#if PLATFORM_WINDOWS
    TSharedPtr<struct FWinWheel> WinWheel;
    void ToggleWheelPanel();
#endif
    virtual void BeginPlay() override;
    virtual void PossessedBy(AController* NewController) override;
    virtual void Tick(float Delta) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved,
        FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    UPROPERTY(EditAnywhere,Config,Category="Vehicle setup",meta=(Units="kg",ClampMin="500",ClampMax="2500")) float VehicleMassKg=1120;
    UPROPERTY(EditAnywhere,Config,Category="Vehicle setup",meta=(ClampMin="0.3",ClampMax="0.7")) float FrontWeightFraction=.58f;
    UPROPERTY(EditAnywhere,Config,Category="Vehicle setup",meta=(Units="cm",ClampMin="25",ClampMax="90")) float CenterOfGravityHeightCm=50;
    UPROPERTY(EditAnywhere,Config,Category="Vehicle setup",meta=(Units="cm",ClampMin="-25",ClampMax="25")) float LateralCenterOfGravityCm=0;
    UPROPERTY(EditAnywhere,Config,Category="Suspension",meta=(ClampMin="10000",ClampMax="150000")) float FrontSpringRate=50000;
    UPROPERTY(EditAnywhere,Config,Category="Suspension",meta=(ClampMin="10000",ClampMax="150000")) float RearSpringRate=50000;
    UPROPERTY(EditAnywhere,Config,Category="Suspension",meta=(ClampMin="0.1",ClampMax="1")) float FrontDampingRatio=.45f;
    UPROPERTY(EditAnywhere,Config,Category="Suspension",meta=(ClampMin="0.1",ClampMax="1")) float RearDampingRatio=.45f;
    UPROPERTY(EditAnywhere,Config,Category="Powertrain",meta=(ClampMin="50",ClampMax="900")) float EngineTorqueNm=300;
    UPROPERTY(EditAnywhere,Config,Category="Powertrain") float FrontBrakeTorqueNm=1500;
    UPROPERTY(EditAnywhere,Config,Category="Powertrain") float RearBrakeTorqueNm=1000;
    UPROPERTY(EditAnywhere,Config,Category="Suspension") float SuspensionMaxRaiseCm=8;
    UPROPERTY(EditAnywhere,Config,Category="Suspension") float SuspensionMaxDropCm=12;
    UPROPERTY(EditAnywhere,Config,Category="Tires") float TireGrip=1;
    UPROPERTY(EditAnywhere,Config,Category="Steering") float MaxSteeringDeg=30;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class USpringArmComponent> CameraBoom;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Exterior;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> WheelHardware;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> DriverBody;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> SteeringWheel;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> UpperArm[2];
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Forearm[2];
    FCarCornerReading ReadCorner(int32 WheelIndex) const;
    bool bWheelTelemetryOpen = false;
    TArray<FWheelHistorySample> WheelHistory;
    bool BrakeLightsOn() const { return bBrakeLightsOn; }
    FVector DriverEye() const { return HillCourse ? FVector(-18,-34,118) : FVector(-29,-34,120); }
    static constexpr float CockpitPitch = -4.f;
    static constexpr float CockpitFov = 94.f;
    void ToggleWheelTelemetry();
    class UChaosWheeledVehicleMovementComponent* Movement() const;
    FVector DesiredCOM() const;
    void ApplySetup();
    void ResetCar();
    void Bounce();
    void RequestBounce(){if(!bBenchRunning)Bounce();}
    void SetControls(float Throttle,float Brake,float Steer);
    void ThrottleInput(float Value);
    void BrakeInput(float Value);
    void SteeringInput(float Value);
    FCarTour Tour;
    FSpringComparison SpringComparison;
    FSetupStudy Study;
    void StartSkidComparison();
    void StartWheelReplay();
    void EndSetupStudy();
    void ToggleReplayPause();
    void RestartWheelReplay();
    void StepReplayBack();
    void StepReplayForward();
    void StartSpringComparison();
    void EndSpringComparison();
    void LeavePresentation();
    void StartTour();
    void EndTour();
    virtual void CalcCamera(float Delta, FMinimalViewInfo& View) override;
    void CameraToggle();
    void ToggleCockpit();
    void ControllerRightStick();
    ECarDriveView DriveView = ECarDriveView::Chase;
    void ApplyCameraView();
    void ShiftGear(int32 Direction);
    void ShiftUp(){ShiftGear(1);}
    void ShiftDown(){ShiftGear(-1);}
    bool bRaceHill = true;
    ERoadCar RoadCar=ERoadCar::Midnight;
    const TCHAR* SelectedCarName() const { return bRaceHill ? RoadCars::Name(RoadCar) : TEXT("Lab"); }
    void SetCarDefaults();
    void CycleCar();
    TSharedPtr<class FJsonObject> OriginalSetup;
    // The onboard clock starts with the car already moving at about 20 km/h.
    double HillGridOffsetCm() const { return bRaceHill ? -165. : -550.; }
    bool IsRaceHill() const { return HillCourse && bRaceHill; }
    bool bRacePadTest = false;
    bool UsesRaceCar() const { return bRaceHill && (HillCourse || bOnCircuit || bDirtPad || bRacePadTest); }
    bool bHillSequential = false;
    void ToggleTransmission();
    void GearStickInput(float Value);
    bool bGearStickHeld=false;
    FVector2f AxleScrub = FVector2f::ZeroVector; // Front, rear, from grounded tires.
    void ReverseToggle();
    void ApplyDrivingPedals();
    float AcceleratorPedal=0.f, BrakePedal=0.f;
    bool bPedalReverse=false;
    void HandbrakeOn();
    void HandbrakeOff();
    void SetupToggle();
    float FrontBiasPct=0; // Zero keeps the car's original brake proportioning.
    static constexpr int32 BiasRow=15;
    static constexpr int32 SetupCount=BiasRow+1;
    static constexpr int32 TireTypeRow=SetupCount;
    static constexpr int32 BalanceRow=TireTypeRow+1;
    static constexpr int32 TractionRow=BalanceRow+1;
    static constexpr int32 ABSRow=TractionRow+1;
    static constexpr int32 EngineVolumeRow=ABSRow+1;
    static constexpr int32 TireVolumeRow=EngineVolumeRow+1;
    static constexpr int32 GarageRowCount=TireVolumeRow+1;
    FCarDriverAids DriverAids;
    ECarTire TireType=ECarTire::Racing;
    EDirtBalance DirtBalance=EDirtBalance::Sport;
    int32 EngineVolume=100, TireVolume=100;
    void LoadAudioPreferences();
    void SetupUp(){if(bHistoryOpen)SelectBenchHistory(-1);else SetupRow=(SetupRow+GarageRowCount-1)%GarageRowCount;}
    void SetupDown(){if(bHistoryOpen)SelectBenchHistory(1);else SetupRow=(SetupRow+1)%GarageRowCount;}
    void SetupLess(){if(bTraceOpen)MoveTraceCursor(-1);else if(!bHistoryOpen)AdjustSetup(-1);}
    void SetupMore(){if(bTraceOpen)MoveTraceCursor(1);else if(!bHistoryOpen)AdjustSetup(1);}
    void AdjustSetup(int Direction);
    FString SetupLabel(int Row) const;
    FString SetupName(int Row) const;
    FString SetupValue(int Row) const;
    TArray<float> ExpectedStaticLoadsN() const;
    float EstimatedAxleFrequencyHz(bool Front) const;
    void OpenGarage();
    void DriveTrack();
    void DriveRally();
    TSharedPtr<struct FMiniRallyRoad,ESPMode::ThreadSafe> MiniRallyRoad;
    bool bRoadWear=true;
    void SetRoadWear(bool Enabled);
    void RecoverRally();
    bool OnRally() const { return bOnCircuit && bRally; }
    bool OnLooseCourse() const { return OnRally() || bDirtPad || (HillCourse && HillCourse->IsRallyStage()); }
    bool bDirtPad=false;
    bool bWinterPad=false;
    bool OnSnow() const { return bDirtPad && bWinterPad; }
    void DriveDirtPad(){StartDirtPad(false);}
    void DriveWinterPad(){StartDirtPad(true);}
    bool bSurfaceSite=false;
    int SurfaceLane=0;
    void StartDirtPad(bool Winter,bool Lab=false);
    void NextSurface();
    void PreviousSurface();
    void CycleSurfaceTire();
    void JumpStart();
    float FlightTime=0,LastFlight=0;
    bool bWasGrounded=false;
    UPROPERTY(Transient) TObjectPtr<AActor> DirtSite;
    class USplineComponent* CircuitRoute() const;
    void DriveHillClimb();
    void DriveHillRoute(const struct FCarRoute& Route);
    FString HillRouteKey;
    void DriveHillClimbInView(ECarDriveView View);
    void RecoverHillClimb();
    void HillPracticeOrGhost();
    void StagePractice(int32 Gate);
    bool bHillShadows = false;
    FHillRun Hill;
    FHillRecord HillBest;
    FHillRecord HillReference;
    float HillLookYaw = 0;
    float HillLookPitch = 0;
    float HillSpeedFov = 0;
    UPROPERTY(Transient) TObjectPtr<ACarHillCourse> HillCourse;
    void DrivePad();
    void SelectCircuitDriver(ECarCircuitDriver Driver);
    void ToggleAI();
    void ToggleLimitDriver();
    bool IsAIDriving() const { return CircuitDriver != ECarCircuitDriver::Human; }
    void SaveSetup();
    void LoadSetup();
    void RestoreBaseline();
    static constexpr int32 SlotCount=6;
    void NextSetupSlot(){if(bTraceOpen){if(!bSkidTrace)TraceCorner=(TraceCorner+1)%4;}else if(!bHistoryOpen)SetupSlot=(SetupSlot+1)%SlotCount;}
    void OpenSetups();
    void RefreshSlots();
    void LoadStartupSetup();
    void ToggleStartupSetup();
    void ShowSetupFolder();
    void BeginRenameSetup();
    void EndRenameSetup();
    void RenameSetup(const FString& NewName);
    FString SetupTip(int32 Row) const;
    TSharedPtr<class SWidget> RenamePanel;
    TSharedPtr<class SEditableTextBox> NameEditor;
    void RememberSetup();
    bool SetupModified() const;
    TArray<float> SavedSetupValues;
    FString SetupTitle;
    int32 NamedSlot=INDEX_NONE;
    int32 StartupSlot=INDEX_NONE;
    int32 HelpTopic=0;
    FString SlotSummary[SlotCount];
    FString SlotDetails[SlotCount];
    FString SlotMessage;
    bool bConfirmSave=false;
    int32 ConfirmSlot=INDEX_NONE;
    FString ConfirmTitle;
    bool SaveSetupFile(const FString& Path) const;
    bool LoadSetupFile(const FString& Path);
    static bool IsSetupJsonValid(const TSharedPtr<class FJsonObject>& Object);
    bool LoadSetupJson(const TSharedPtr<class FJsonObject>& Object);
    FString DescribeSetupDifferences(const TSharedPtr<class FJsonObject>& A,const TSharedPtr<class FJsonObject>& B) const;
    TSharedRef<class FJsonObject> SetupJson() const;
    void ExportDesignRequest();
    FCarLapGhost Ghost;
    void ToggleLapGhost();
    void UpdateTrackDriver(float Delta);
    void GarageAction(FName Action);
    void MenuAction(FName Action);
    void OpenTracks();
    void OpenControls();
    void QuickKey(FKey Key);
    void QuickAction(FName Action);
    void CloseQuickMenu();
    UPROPERTY(Transient) TObjectPtr<UInputComponent> QuickInput;
    UPROPERTY(Transient) TObjectPtr<UInputComponent> WheelMenuInput;
    void OpenPresets();
    void ApplyPreset(int32 Index);
    int32 PresetChoice=0;
    enum class EQuickPage { Closed, Tracks, Controls, Setups, Presets, Help };
    EQuickPage QuickPage=EQuickPage::Closed;
    TWeakObjectPtr<APlayerController> QuickOwner;
    bool SelectQuickPage(EQuickPage Page);
    int32 TrackChoice=0;
    void EnableMenuInput();
    void ControllerAccept();
    void ControllerRelease();
    void ControllerBack();
    void ControllerTop();
    void ControllerGarage(){bControllerMenuOpen=false;SetupToggle();}
    void ControllerHistory(){bControllerMenuOpen=false;ToggleBenchHistory();}
    void ControllerMenuStep(int32 Direction);
    void ControllerMenuPrevious(){ControllerMenuStep(-1);}
    void ControllerMenuNext(){ControllerMenuStep(1);}
    void ControllerUp();
    void ControllerDown(){if(bControllerMenuOpen)ControllerMenuStep(1);else if(bSetupOpen)SetupDown();else ToggleTransmission();}
    void ControllerLeft(){if(bControllerMenuOpen)ControllerMenuStep(-1);else if(bSetupOpen)SetupLess();}
    void ControllerRight(){if(bControllerMenuOpen)ControllerMenuStep(1);else if(bSetupOpen)SetupMore();}
    static constexpr int32 ControllerMenuCount=10;
    bool bControllerMenuOpen=false,bControllerHandbrakeHeld=false;
    bool bWheelHandbrakeHeld=false;
    int32 ControllerMenuSelection=0;
    void StartBench();
    void CancelBench();
    void UpdateBench(float Delta);
    void FinishBench(bool Completed,const FString& Reason);
    TSharedRef<class FJsonObject> BenchProtocolConditions() const;
    void StartBumpTest();
    void StartSmoothBumpTest();
    void StartSkidpadTest(){StartSkidpadProtocol(1);}
    void StartSkidpadOppositeTest(){StartSkidpadProtocol(-1);}
    void StartSkidpadProtocol(int32 Direction);
    void UpdateSkidpadTest(float Delta);
    void FinishSkidpadTest(bool Completed,const FString& Reason);
    bool VerifySkidpadSurface(const TSharedPtr<class FJsonObject>& Config,FString& Reason) const;
    bool IsSkidpadExperimentActive() const{return bBenchRunning&&Bench.bSkidpad;}
    int32 SkidpadDirection() const{return Skidpad.Direction;}
    void StartBumpProtocol(bool Smooth);
    bool VerifySmoothBumpGeometry(const TSharedPtr<class FJsonObject>& Config,FString& Reason,TSharedPtr<class FJsonObject>* Audit=nullptr) const;
    bool ConfigureSmoothSpatialStudy(int32 Segments);
    bool ConfigureSmoothEntryPhase(int32 Quarter);
    bool ApplySmoothSpatialStudy(const TSharedPtr<class FJsonObject>& Config,const FString& BaseDigest,FString& Reason);
    void RestoreSmoothSpatialStudy();
    bool IsSmoothSpatialStudyRestored() const{return !bSpatialRoadActive&&bSpatialRoadRestored;}
    static bool IsBumpProtocol(const FString& Protocol){return Protocol==TEXT("bump_lane_v1")||Protocol==TEXT("smooth_bump_lane_v1");}
    bool IsSmoothBumpExperiment() const{return Bump.bSmooth;}
    bool IsBumpExperimentActive() const{return bBenchRunning&&Bench.bBumpLane;}
    void UpdateBumpTest(float Delta);
    void FinishBumpTest(bool Completed,const FString& Reason);
    TSharedRef<class FJsonObject> CreateExperimentResult(const FString& Protocol,bool Completed,const FString& Reason,const TSharedRef<class FJsonObject>& Conditions) const;
    void PersistExperimentResult(const TSharedRef<class FJsonObject>& Result);
    void BeginExperimentClock();
    bool ConfigureExperimentStepStudy(int32 Hz);
    void ActivateExperimentClock();
    bool CheckExperimentTick(float Delta);
    void RestoreExperimentClock(const TSharedPtr<class FJsonObject>& Result=nullptr);
    void AddExperimentClockConditions(const TSharedRef<class FJsonObject>& Conditions) const;
    bool IsExperimentClockActive() const{return bExperimentClockActive;}
    bool bBenchRunning=false;
    FString BenchStatus,BenchReportPath;
    TSharedPtr<class FJsonObject> LastBenchResult;
    void RefreshBenchHistory(const FString& Directory=FString());
    void ToggleBenchHistory();
    void SelectBenchHistory(int Direction);
    void PinBenchReference();
    void ToggleBenchHistoryFilter();
    void LoadSelectedBenchSetup();
    void SaveBenchHistorySelection();
    TSharedPtr<class FJsonObject> SelectedBenchResult() const;
    static bool AreBenchResultsComparable(const TSharedPtr<class FJsonObject>& A,const TSharedPtr<class FJsonObject>& B,FString& Reason);
    static bool IsBenchResultValid(const TSharedPtr<class FJsonObject>& Object);
    void ToggleBenchTrace();
    void RefreshBenchTrace();
    void MoveTraceCursor(int32 Direction,bool Fine=false);
    void TraceFineLess(){MoveTraceCursor(-1,true);}
    void TraceFineMore(){MoveTraceCursor(1,true);}
    void TracePeak();
    void ToggleTraceRaw(){if(bTraceOpen&&!bSkidTrace)bTraceRaw=!bTraceRaw;}
    FCarBumpTrace TraceA,TraceB;
    FCarSkidpadTrace SkidTraceA,SkidTraceB;
    uint32 TraceRevision=0;
    FString TraceMessage,TraceReferenceMessage;
    bool bTraceOpen=false,bTraceRaw=false,bTraceOverlay=false,bSkidTrace=false;
    int32 TraceCorner=0;
    double TraceCursorX=0;
    TArray<TSharedPtr<class FJsonObject>> BenchHistory;
    TSharedPtr<class FJsonObject> BenchReference;
    bool bHistoryOpen=false,bHistoryIncludeBatch=false;
    int32 BenchHistorySelection=0;
    int32 SetupSlot=0;
    FString GarageMessage=TEXT("Adjust the car, save a setup, then choose a driver.");
    ECarCircuitDriver CircuitDriver=ECarCircuitDriver::Human;
    FLimitDriverState LimitDriver;
    bool bOnCircuit=false;
    int32 CompletedLaps=0;
    float CurrentLapTime=0,LastLapTime=0,BestLapTime=0,TargetSpeedKmh=0,CrossTrackErrorM=0,TrackProgress=0;
    class ACarLabTrack* LabTrack=nullptr;
    bool bSetupOpen=false,bReverse=false,bTestMode=false,bShowForces=true;
    int32 SetupRow=0;
    int32 SetupRevision=0;
    void RecordControlChange();
    float Throttle=0,Brake=0,Steering=0;
    FString TelemetryPath;
    FString DrivingHits, PhysicsHits;
    void MarkTelemetry();
    void ReviewTelemetry();
    void ShowTelemetryFolder();
    bool bLogEveryFrame=false;
    bool bLogWriteFailed=false, bLogDataLost=false;
    bool LogMarkerPending() const { return bLogMarkPending || PhysicsMarkerPending!=0; }
    bool LogMarkerSaving() const;
    FString LogMessage;
    bool bReportPending=false;
    int32 LogMarker=0;
    double LogMarkerTime=-10.;
private:
    UPROPERTY(Transient) TObjectPtr<UInputComponent> TourInput;
    int32 BrakeLampSlot = INDEX_NONE;
    int32 RunningLampSlot = INDEX_NONE;
    int32 ReverseLampSlot = INDEX_NONE, WhiteLampSlot = INDEX_NONE;
    bool bReverseLightsOn = false;
    bool bBrakeLightsOn = false;
    UPROPERTY(Transient) TObjectPtr<class ULevelStreamingDynamic> HillLevel;
    TArray<TWeakObjectPtr<AActor>> HiddenFacilityScenery;
    void ResetAtStartTransform();
    void UpdateHillClimb(float Delta);
    void ApplyHillCamera(float Delta, FMinimalViewInfo& View);
    void FrameLabCamera(float Delta, FMinimalViewInfo& View);
    void CreateDriver();
    void PoseDriver(float RoadAngle);
    float RoadWheelAngle() const;
    void LeaveHillClimb();
    void UpdateWheelHistory();
    bool IsHumanDriving() const;
    void UpdateGripFeedback(float Delta);
    uint64 GripRumbleHandle = 0;
    void ResetGhostAttempt(bool AllowGridStart);
    void UpdateGhostLap(float Delta,float Distance,float Length,const FVector& Centerline);
    void ShowGhostPose();
    void HideGhostPose();
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GhostShell;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> GhostWheels;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> GhostMaterial;
    bool bHillRequested = false;
    bool bTourRequested = false;
    bool bSpringFilmRequested=false;
    void SetPresentationInput(bool Enable);
    bool bWheelFilmRequested=false;
    void BeginStudyPass();
    void UpdateSetupStudy(float Delta);
    void RecordWheelFrame();
    void DisplayWheelFrame(int32 Index);
    friend struct FCarHillFilm;
    void CreateReplayModel();
    UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> ReplayBody;
    UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> ReplayShell;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> ReplayHardware;
    void BeginSpringPass();
    void UpdateSpringComparison(float Delta);
    void CaptureSpringPoint(const FSpringPoint& Point);
    void UpdateTour(float Delta);
    void FinishTourCapture();
    UPROPERTY(Transient) TObjectPtr<class UCarDrivingAudio> DrivingAudio;
    UPROPERTY(Transient) TObjectPtr<class UCarTireEffects> TireEffects;
    FString AudioPreferencesPath;
    bool bExperimentClockActive=false,bExperimentClockReady=false,bExperimentClockApplied=false,bPriorFixedTimeStep=false;
    FDelegateHandle ExperimentClockActivation;
    TWeakObjectPtr<class UWorld> ExperimentPhysicsWorld;
    double PriorPhysicsAsyncDelta=-1;
    double PriorFixedDelta=0,ExperimentWallStart=0;
    double ExperimentStepSeconds=1./120.;
    int32 ExperimentStudyHz=0;
    double ExperimentPreviousSolverTime=0,ExperimentSolverMinDt=1e6,ExperimentSolverMaxDt=0;
    double ExperimentAdvanceMin=1e6,ExperimentAdvanceMax=0;
    int32 ExperimentSolverSamples=0;
    float ExperimentMinDt=1e6f,ExperimentMaxDt=0;
    int32 ExperimentTickCount=0;
    int32 SpatialStudySegments=0,RoadEntryPhaseQuarter=-1;
    bool bSpatialRoadActive=false,bSpatialRoadRestored=true;
    UPROPERTY() TArray<TObjectPtr<class UStaticMesh>> SpatialOriginalMeshes;
    TArray<TWeakObjectPtr<class UStaticMeshComponent>> SpatialComponents;
    TArray<int32> SpatialOriginalMobility;
    TArray<FVector> SpatialOriginalLocations;
    FCarBenchState Bench;
    FBumpRunState Bump;
    FSkidpadRunState Skidpad;
    FString HistoryDirectory,HistorySelectedId,HistoryReferenceId;
    bool bHistoryTransient=false,bHistoryPreferencesLoaded=false;
    FTransform StartTransform;
    double LogAccumulator=0;
    bool bLogMarkPending=false,bLastLogLever=false;
    double LogLastTime=-1.,LogDistanceM=0.;
    FVector LogVelocity=FVector::ZeroVector,LogPosition=FVector::ZeroVector;
    void StartTelemetry();
    void AppendDrivingChannels();
    const TCHAR* TelemetryVenue() const;
    FString Telemetry;
    friend struct FCarPhysicsLog;
    TSharedPtr<struct FCarLogWriter> LogWriter;
    enum class ELogFile : uint8 { Driver, Physics, Setup };
    bool bPhysicsHeaderQueued=false;
    int32 PhysicsMarkerPending=0;
    void QueueTelemetry(ELogFile File,const FString& Text,bool Marker=false);
    void TickTelemetryWriter();
    void FlushTelemetry();
    void FinishTelemetry();
    void WriteSetupEvent();
    void ResetToTransform(const FTransform& Transform,bool DirtPad=false);
    void StartCircuit(bool Rally);
    bool bRally=false;
    UPROPERTY(Transient) TObjectPtr<USplineComponent> RallyRoute;
    USplineComponent* BuildRallyCourse();
    void UpdateLimitDriver(float Delta, float Distance, const FVector& Nearest);
    float LastTrackDistance=0,DistanceThisLap=0;
    bool bTrackDistanceValid=false;
};

UCLASS() class CARSIM_API UCarAssetTools : public UBlueprintFunctionLibrary {
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable,Category="Vehicle assets") static class UPhysicsAsset* BuildChassisPhysics(class USkeletalMesh* Mesh);
    UFUNCTION(BlueprintCallable,Category="Vehicle assets") static FString DescribeRig(class USkeletalMesh* Mesh);
};

UCLASS() class CARSIM_API ACarLabHUD : public AHUD {
    GENERATED_BODY()
public:
    static constexpr float MenuBarHeight=44.f;
    static float LayoutScale(float Width,float Height,bool Garage) {
        if (Width<=0 || Height<=0) return 0;
        return Garage ? FMath::Min3(1.5f,Width/1440.f,Height/(900.f+MenuBarHeight))
                      : FMath::Min3(Width/1440.f,Height/810.f,1.5f);
    }
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;
    void DrawSetupStudy(ACarPawn* Car);
    void DrawSpringComparison(ACarPawn* Car);
    void DrawTour(ACarPawn* Car);
    void DrawMenuBar(ACarPawn* Car,float Scale,float Width);
    void DrawQuickMenu(ACarPawn& Car);
    void DrawCornerHistory(const ACarPawn* Car,int32 Wheel,float X,float Y,float W,float H,float Scale,float MaxLoad);
    void DrawWheelTelemetry(ACarPawn* Car,float Scale,float X,float Y,float Width);
    void DrawHillStage(const ACarPawn& Car,float Scale,float Width,float Height);
    void DrawHillPaceNote(const ACarPawn& Car,float Scale,float Right,float Bottom);
    void DrawBenchTrace(ACarPawn* Car,float Scale,float Width,float Height);
    void DrawSkidpadTrace(ACarPawn* Car,float Scale,float Width,float Height);
private:
    FCarHUDCache LayoutCache;
    void DrawCachedTrace(const ACarPawn& Car, FVector2D Origin, FVector2D Extent, TFunctionRef<void()> DrawPlots);
    UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> TraceTexture;
    TWeakObjectPtr<const ACarPawn> TraceOwner;
    uint32 CachedTraceRevision=0;
    int32 CachedCorner=INDEX_NONE;
    bool bCachedRaw=false;
};

UCLASS() class CARSIM_API ACarLabGameMode : public AGameModeBase {
    GENERATED_BODY()
public:
    ACarLabGameMode();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
private:
    FString TestName;
    float Elapsed=0,MaxSpeed=0,BrakeStartSpeed=0,BrakeEndSpeed=0,StartYaw=0,TurnYaw=0,BounceMin=1e9f,BounceMax=-1e9f;
    FVector DriveStart=FVector::ZeroVector;
    bool bBounced=false,bWroteReport=false;
    TArray<float> SettledLoads;
    void FinishTest(ACarPawn* Car);
    void FinishAITest(ACarPawn* Car);
    void TickCircuitHandlingTest(ACarPawn* Car);
    TSharedPtr<struct FCarDrivingRun> DrivingRun;
    TSharedPtr<struct FCarPerformanceLab> Performance;
    bool TickPerformance(ACarPawn* Car);
    void TickDrivingSuite(ACarPawn* Car,float Delta);
    void TickRallyTest(ACarPawn* Car,float Delta);
    void TickRallyGroundTest(ACarPawn* Car);
    UFUNCTION() void RecordRallyHit(AActor* Self,AActor* Other,FVector Impulse,const FHitResult& Hit);
    void TickRallyBrakeTest(ACarPawn* Car);
    void TickDirtPadTest(ACarPawn* Car);
    void TickSeasonTest(ACarPawn* Car);
    void TickTireTypesTest(ACarPawn* Car);
    float GravelTime=0, DirtTime=0;
    void FinishGarageTest(ACarPawn* Car);
    void FinishHistoryTest(ACarPawn* Car);
    void FinishTraceTest(ACarPawn* Car);
    void TickWorkflowTest(ACarPawn* Car);
    bool bSawBrakeSegments=false,bSawBrakeRelease=false,bSawFiveSeconds=false;
    void TickGhostTest(ACarPawn* Car);
    bool bGhostSeen=false;
    void TickSetupStudyTest(ACarPawn* Car);
    void TickSpringComparisonTest(ACarPawn* Car);
    void TickTourTest(ACarPawn* Car);
    TArray<FVector> HillLine;
    TArray<double> HillLimits;
    double HillMaxOffset=0., HillMaxOffsetAt=0.;
    bool PlanHillLine(const ACarHillCourse& Course, const FString& PlanPath);
    void TickHillCalibrationTest(ACarPawn* Car);
    void TickHillClimbTest(ACarPawn* Car);
    void TickRallyStageTest(ACarPawn* Car);
    void TickHillHandlingTest(ACarPawn* Car);
    void TickHillCornerTest(ACarPawn* Car);
    void TickHillResponseTest(ACarPawn* Car);
    void TickHillSoundTest(ACarPawn* Car);
    void TickHillGravelAudioTest(ACarPawn* Car);
    void TickHillPowerTest(ACarPawn* Car);
    void TickPowerTurnTest(ACarPawn* Car);
    void TickHillTurnaroundTest(ACarPawn* Car);
    double TurnSlipSum=0., TurnSampleTime=0., TurnWheelspinSum=0., TurnTravelM=0.;
    void TickHillBrakeTest(ACarPawn* Car);
    void TickDriverAidsTest(ACarPawn* Car);
    void TickHillShoulderTest(ACarPawn* Car);
    void TickHillObstacleTest(ACarPawn* Car);
    void TickHillParkingTest(ACarPawn* Car);
    void TickReverseDriveTest(ACarPawn* Car);
    void TickHillReverseTest(ACarPawn* Car);
    UFUNCTION() void RecordHillObstacleHit(AActor* Self, AActor* Other, FVector Impulse, const FHitResult& Hit);
    FName ExpectedHillObstacle;
    int32 HillPowerPass = 0;
    float PeakBrakingSideslipDeg = 0;
    double LastHillMilestone=0;
    void TickMenuTest(ACarPawn* Car);
    void FinishControllerTest(ACarPawn* Car);
    void TickAudioTest(ACarPawn* Car);
    void TickGripAudioTest(ACarPawn* Car);
    void TickTireEffectsTest(ACarPawn* Car);
    static void WriteLabTest(const FString& Name,TSharedRef<FJsonObject> Data,bool Passed);
    TSharedPtr<FJsonObject> GripReport;
    double GripSlipSum[2]={}, GripSamples=0;
    float GarageAudioRms = 0;
    void TickPreview(ACarPawn* Car);
    int32 WorkflowStage=0;
    TSharedPtr<class FJsonObject> WorkflowReference;
    FString WorkflowReferencePath,PreviewPath;
    bool bPreviewRequested=false,bGhostPreview=false;
    float AITestMaxError=0, AICornerTime=0, AICornerSpeedSum=0, AIGripTime=0, AIBackoffTime=0, AIBrakingTime=0;
    float AIMaxCornerG=0, AIPeakSlipDeg=0, AIFirstLap=0;
    bool bAITestStarted=false;
    bool bBenchTestStarted=false;
    void TickTimingTest(ACarPawn* Car,float Delta);
    void TickStepStudy(ACarPawn* Car,float Delta);
    TSharedPtr<class FJsonObject> StepStudyChecks;
    TArray<TSharedPtr<class FJsonValue>> TimingRuns;
    float TimingWait=0,TimingWallFPS=0;
    double TimingLastWall=0,TimingWallDtSum=0;
    int32 TimingWallTicks=0;
    bool bTimingWaitingForRestore=false,bTimingInitialFixed=false;
    double TimingInitialDelta=0;
    double TimingInitialPhysicsDelta=-1;
};

UCLASS() class CARSIM_API ACarLabTrack : public AActor {
    GENERATED_BODY()
public:
    ACarLabTrack();
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class USplineComponent> Route;
    UPROPERTY(EditAnywhere) float StraightSpeedKmh=43.2f;
    UPROPERTY(EditAnywhere) float CornerSpeedKmh=32.4f;
    UPROPERTY(EditAnywhere) FString BumpLaneConfigDigest;
    UPROPERTY(EditAnywhere) FString SmoothLaneConfigDigest;
};
