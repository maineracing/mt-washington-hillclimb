#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "Kismet/KismetSystemLibrary.h"

namespace {
struct FSetupField {const TCHAR* Key;const TCHAR* Label;const TCHAR* Unit;float ACarPawn::*Value;float Min,Max,Step;int Decimals;};
const FSetupField Fields[]={
    {TEXT("mass_kg"),TEXT("Vehicle mass"),TEXT("kg"),&ACarPawn::VehicleMassKg,500,2500,20,0},
    {TEXT("front_weight_fraction"),TEXT("Front weight"),TEXT("%"),&ACarPawn::FrontWeightFraction,.3f,.7f,.01f,0},
    {TEXT("cg_height_cm"),TEXT("CG Z / root"),TEXT("cm"),&ACarPawn::CenterOfGravityHeightCm,25,90,2,0},
    {TEXT("cg_right_cm"),TEXT("CG right offset"),TEXT("cm"),&ACarPawn::LateralCenterOfGravityCm,-25,25,1,0},
    {TEXT("front_spring_n_m"),TEXT("Front spring"),TEXT("N/m"),&ACarPawn::FrontSpringRate,10000,150000,5000,0},
    {TEXT("rear_spring_n_m"),TEXT("Rear spring"),TEXT("N/m"),&ACarPawn::RearSpringRate,10000,150000,5000,0},
    {TEXT("front_damping_ratio"),TEXT("Front damping"),TEXT("ratio"),&ACarPawn::FrontDampingRatio,.1f,1,.05f,2},
    {TEXT("rear_damping_ratio"),TEXT("Rear damping"),TEXT("ratio"),&ACarPawn::RearDampingRatio,.1f,1,.05f,2},
    {TEXT("bump_travel_cm"),TEXT("Bump travel"),TEXT("cm"),&ACarPawn::SuspensionMaxRaiseCm,3,16,1,0},
    {TEXT("droop_travel_cm"),TEXT("Droop / free length"),TEXT("cm"),&ACarPawn::SuspensionMaxDropCm,8,22,1,0},
    {TEXT("tire_grip_multiplier"),TEXT("Tire grip"),TEXT("x"),&ACarPawn::TireGrip,.5f,1.5f,.05f,2},
    {TEXT("max_steering_deg"),TEXT("Maximum steering"),TEXT("deg"),&ACarPawn::MaxSteeringDeg,15,40,1,0},
    {TEXT("engine_torque_nm"),TEXT("Engine torque"),TEXT("Nm"),&ACarPawn::EngineTorqueNm,50,900,25,0},
    {TEXT("front_brake_nm"),TEXT("Front brake / wheel"),TEXT("Nm"),&ACarPawn::FrontBrakeTorqueNm,200,3000,100,0},
    {TEXT("rear_brake_nm"),TEXT("Rear brake / wheel"),TEXT("Nm"),&ACarPawn::RearBrakeTorqueNm,200,3000,100,0}
};
FString SlotPath(int Slot){return FPaths::ProjectSavedDir()/TEXT("Setups")/FString::Printf(TEXT("Setup_%d.json"),Slot+1);}
bool WriteJson(const FString& Path,TSharedRef<FJsonObject> Object){
    FString Data;auto Writer=TJsonWriterFactory<>::Create(&Data);
    if(!FJsonSerializer::Serialize(Object,Writer))return false;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".tmp");
    if(FFileHelper::SaveStringToFile(Data,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        && IFileManager::Get().Move(*Path,*Temp,true,true))return true;
    IFileManager::Get().Delete(*Temp);
    return false;
}
bool ParseSetup(const TSharedPtr<FJsonObject>& O,TArray<float>& Parsed,FCarDriverAids& Aids){
    if(!O.IsValid())return false;
    double Version=0;FString Geometry,Model;const TSharedPtr<FJsonObject>* Values=nullptr;
    if(!O->TryGetNumberField(TEXT("schema_version"),Version)||Version!=1||!O->TryGetStringField(TEXT("vehicle_geometry_revision"),Geometry)||Geometry!=TEXT("midnight-0.5.0")||!O->TryGetStringField(TEXT("physics_model"),Model)||Model!=TEXT("rigid_chassis_direct_wheel_springs_v1")||!O->TryGetObjectField(TEXT("parameters"),Values))return false;
    Parsed.Reset();
    for(const auto& F:Fields){double V=0;if(!(*Values)->TryGetNumberField(F.Key,V)||!FMath::IsFinite(V)||V<F.Min-1.e-5||V>F.Max+1.e-5)return false;Parsed.Add(float(V));}
    // Setups written before driver aids were adjustable used the mode defaults.
    Aids=FCarDriverAids{};
    if (!O->HasField(TEXT("driver_aids"))) return true;
    const TSharedPtr<FJsonObject>* Saved=nullptr;
    if (!O->TryGetObjectField(TEXT("driver_aids"),Saved)) return false;
    auto Read=[&](const TCHAR* Key,ECarAssist Max,ECarAssist& Level) {
        FString Value;
        if (!(*Saved)->TryGetStringField(Key,Value)) return false;
        for (int32 I=0; I<=int32(Max); ++I) {
            if (Value==FCarDriverAids::Label(ECarAssist(I))) { Level=ECarAssist(I); return true; }
        }
        return false;
    };
    return Read(TEXT("traction_control"),ECarAssist::Auto,Aids.Traction) && Read(TEXT("abs"),ECarAssist::High,Aids.ABS);
}
}

void ACarPawn::LoadAudioPreferences()
{
    FString Data;
    TSharedPtr<FJsonObject> Preferences;
    if (!FFileHelper::LoadFileToString(Data, *AudioPreferencesPath)
        || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data), Preferences) || !Preferences) return;
    int32 Value;
    if (Preferences->TryGetNumberField(TEXT("engine_percent"), Value)) EngineVolume=FMath::Clamp(Value,0,100);
    if (Preferences->TryGetNumberField(TEXT("tire_percent"), Value)) TireVolume=FMath::Clamp(Value,0,100);
}

FString ACarPawn::SetupName(int Row) const {
    if (Row==TractionRow) return TEXT("Traction control");
    if (Row==ABSRow) return TEXT("ABS");
    if (Row==EngineVolumeRow) return TEXT("Engine volume");
    if (Row==TireVolumeRow) return TEXT("Tire volume");
    return Fields[FMath::Clamp(Row,0,SetupCount-1)].Label;
}
FString ACarPawn::SetupValue(int Row) const {
    if (Row==TractionRow) return FCarDriverAids::Label(DriverAids.Traction);
    if (Row==ABSRow) return FCarDriverAids::Label(DriverAids.ABS);
    if (Row>=EngineVolumeRow) return FString::Printf(TEXT("%d%%"), Row==EngineVolumeRow ? EngineVolume : TireVolume);
    const auto& F=Fields[FMath::Clamp(Row,0,SetupCount-1)];float V=this->*F.Value;
    if(Row==1)V*=100;
    return FString::Printf(TEXT("%.*f %s"),F.Decimals,V,F.Unit);
}
FString ACarPawn::SetupLabel(int Row) const {return SetupName(Row)+TEXT("   ")+SetupValue(Row);}
TArray<float> ACarPawn::ExpectedStaticLoadsN() const {
    // Small-angle rigid chassis on four level linear springs. Lateral load
    // shift is shared between axles in proportion to their wheel rates.
    // This estimate excludes bump stops, chassis contact and tire deflection.
    const float Weight=VehicleMassKg*9.80665f;
    const float Shift=Weight*LateralCenterOfGravityCm/185.f;
    const float FrontShare=FrontSpringRate/(FrontSpringRate+RearSpringRate);
    const float F=Weight*FrontWeightFraction/2,R=Weight*(1-FrontWeightFraction)/2;
    return {F-Shift*FrontShare,F+Shift*FrontShare,R-Shift*(1-FrontShare),R+Shift*(1-FrontShare)};
}
float ACarPawn::EstimatedAxleFrequencyHz(bool Front) const {
    const float CornerMass=VehicleMassKg*(Front?FrontWeightFraction:1-FrontWeightFraction)/2;
    return FMath::Sqrt((Front?FrontSpringRate:RearSpringRate)/CornerMass)/(2*PI);
}
void ACarPawn::AdjustSetup(int Direction){
    if(!bSetupOpen)return;
    if (SetupRow<0 || SetupRow>=GarageRowCount) return;
    if (SetupRow==TractionRow || SetupRow==ABSRow)
    {
        const bool TC=SetupRow==TractionRow;
        auto& Level=TC ? DriverAids.Traction : DriverAids.ABS;
        const auto Max=TC ? ECarAssist::Auto : ECarAssist::High;
        const auto Next=ECarAssist(FMath::Clamp(int32(Level)+Direction,0,int32(Max)));
        if (Next==Level) return;
        Level=Next;
        ResetCar();
        GarageMessage=Level==ECarAssist::Auto ?
            TEXT("Auto uses High on Hill Climb Car, front only in Hill Lab and Off on the circuit and pad.") :
            SetupLabel(SetupRow)+TEXT(". Save the slot to keep this setting.");
        return;
    }
    if (SetupRow>=EngineVolumeRow)
    {
        int32& Volume=SetupRow==EngineVolumeRow ? EngineVolume : TireVolume;
        Volume=FMath::Clamp(Volume+10*Direction,0,100);
        auto Preferences=MakeShared<FJsonObject>();
        Preferences->SetNumberField(TEXT("engine_percent"),EngineVolume);
        Preferences->SetNumberField(TEXT("tire_percent"),TireVolume);
        if (!WriteJson(AudioPreferencesPath,Preferences))
            GarageMessage=TEXT("Volume changed for this session. Could not save audio preferences.");
        return;
    }
    const auto& F=Fields[FMath::Clamp(SetupRow,0,SetupCount-1)];
    this->*F.Value=FMath::Clamp(this->*F.Value+Direction*F.Step,F.Min,F.Max);
    ResetCar();GarageMessage=TEXT("Setup changed. Save the slot to keep this configuration.");
}
TSharedRef<FJsonObject> ACarPawn::SetupJson() const {
    auto O=MakeShared<FJsonObject>();auto Values=MakeShared<FJsonObject>();
    O->SetNumberField(TEXT("schema_version"),1);
    O->SetStringField(TEXT("vehicle_geometry_revision"),TEXT("midnight-0.5.0"));
    O->SetStringField(TEXT("physics_model"),TEXT("rigid_chassis_direct_wheel_springs_v1"));
    auto Aids=MakeShared<FJsonObject>();
    Aids->SetStringField(TEXT("traction_control"),FCarDriverAids::Label(DriverAids.Traction));
    Aids->SetStringField(TEXT("abs"),FCarDriverAids::Label(DriverAids.ABS));
    O->SetObjectField(TEXT("driver_aids"),Aids);
    for(const auto& F:Fields)Values->SetNumberField(F.Key,this->*F.Value);
    O->SetObjectField(TEXT("parameters"),Values);return O;
}
bool ACarPawn::SaveSetupFile(const FString& Path) const {return WriteJson(Path,SetupJson());}
bool ACarPawn::LoadSetupFile(const FString& Path){
    FString Data;TSharedPtr<FJsonObject> O;
    if(!FFileHelper::LoadFileToString(Data,*Path)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),O)||!O.IsValid())return false;
    return LoadSetupJson(O);
}
bool ACarPawn::IsSetupJsonValid(const TSharedPtr<FJsonObject>& O){TArray<float> Parsed;FCarDriverAids Aids;return ParseSetup(O,Parsed,Aids);}
bool ACarPawn::LoadSetupJson(const TSharedPtr<FJsonObject>& O){
    TArray<float> Parsed;FCarDriverAids Aids;if(!ParseSetup(O,Parsed,Aids))return false;
    // Commit only after the entire file has passed validation.
    DriverAids=Aids;
    for(int I=0;I<SetupCount;++I)this->*Fields[I].Value=Parsed[I];
    // BeginPlay applies the startup setup after loading it. Rebuilding Chaos
    // twice before the first physics tick can leave the transmission in neutral.
    if (SetupRevision > 0) ResetCar();
    return true;
}
FString ACarPawn::DescribeSetupDifferences(const TSharedPtr<FJsonObject>& A,const TSharedPtr<FJsonObject>& B) const {
    TArray<float> Parsed;
    FCarDriverAids First,Second;
    if(!ParseSetup(A,Parsed,First)||!ParseSetup(B,Parsed,Second))return TEXT("Setup data unavailable");
    const auto AV=A->GetObjectField(TEXT("parameters")),BV=B->GetObjectField(TEXT("parameters"));
    TArray<FString> Names;
    for(const auto& F:Fields)if(!FMath::IsNearlyEqual(AV->GetNumberField(F.Key),BV->GetNumberField(F.Key),1.e-5))Names.Add(F.Label);
    if (First.Traction!=Second.Traction) Names.Add(SetupName(TractionRow));
    if (First.ABS!=Second.ABS) Names.Add(SetupName(ABSRow));
    if(Names.IsEmpty())return TEXT("Identical setup parameters");
    FString Text;for(int I=0;I<FMath::Min(3,Names.Num());++I){if(I)Text+=TEXT(", ");Text+=Names[I];}
    if(Names.Num()>3)Text+=FString::Printf(TEXT(" +%d more"),Names.Num()-3);
    return Text;
}
void ACarPawn::SaveSetup(){if(bHistoryOpen)return;GarageMessage=SaveSetupFile(SlotPath(SetupSlot))?FString::Printf(TEXT("Saved Setup %d."),SetupSlot+1):TEXT("Could not save the setup.");}
void ACarPawn::LoadSetup(){if(bHistoryOpen)return;GarageMessage=LoadSetupFile(SlotPath(SetupSlot))?FString::Printf(TEXT("Loaded Setup %d."),SetupSlot+1):TEXT("Slot empty or incompatible. Current setup was kept.");}
void ACarPawn::RestoreBaseline(){
    if(bHistoryOpen)return;
    const ACarPawn* Baseline=GetDefault<ACarPawn>();for(const auto& F:Fields)this->*F.Value=Baseline->*F.Value;
    DriverAids=Baseline->DriverAids;
    ResetCar();GarageMessage=TEXT("Startup baseline restored. Saved slots are unchanged.");
}
void ACarPawn::ResetToTransform(const FTransform& Transform){
    if(HillCourse)LeaveHillClimb();
    Movement()->SetUseAutomaticGears(true);
    StartTransform=Transform;ResetCar();CompletedLaps=0;CurrentLapTime=0;LastLapTime=0;BestLapTime=0;
    bTrackDistanceValid=false;DistanceThisLap=0;TrackProgress=0;CrossTrackErrorM=0;
}
void ACarPawn::OpenGarage(){
    CancelBench();
    bControllerMenuOpen=false;
    bTraceOpen=false;
    bHistoryOpen=false;
    CircuitDriver=ECarCircuitDriver::Human;bOnCircuit=false;bSetupOpen=true;bReverse=false;
    ResetToTransform(FTransform(FRotator::ZeroRotator,FVector(-7000,-4000,15)));
    Movement()->SetHandbrakeInput(true);SetControls(0,1,0);
    ApplyCameraView();
    EnableMenuInput();
}
void ACarPawn::EnableMenuInput(){
    if(auto* PC=Cast<APlayerController>(GetController())){
        // Native HUD clicks use the viewport position updated by the mouse event,
        // including display scaling. NoCapture suppresses mouse-down input.
        PC->bShowMouseCursor=true;PC->bEnableClickEvents=true;
        FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        if(GEngine && GEngine->GameViewport)Mode.SetWidgetToFocus(GEngine->GameViewport->GetGameViewportWidget());
        PC->SetInputMode(Mode);
        if(GEngine&&GEngine->GameViewport)GEngine->GameViewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
    }
}
void ACarPawn::DriveTrack(){
    CancelBench();
    bControllerMenuOpen=false;
    bTraceOpen=false;
    bHistoryOpen=false;
    if(!LabTrack){TActorIterator<ACarLabTrack> It(GetWorld());if(It)LabTrack=*It;}
    if(!LabTrack){GarageMessage=TEXT("Track route is missing. Rebuild the facility map.");return;}
    bSetupOpen=false;CircuitDriver=ECarCircuitDriver::Human;bOnCircuit=true;bReverse=false;
    FVector P=LabTrack->Route->GetLocationAtDistanceAlongSpline(0,ESplineCoordinateSpace::World);P.Z=15;
    FRotator R=LabTrack->Route->GetDirectionAtDistanceAlongSpline(0,ESplineCoordinateSpace::World).Rotation();
    ResetToTransform(FTransform(R,P));Movement()->SetHandbrakeInput(false);SetControls(0,0,0);
    ApplyCameraView();
    EnableMenuInput();
}
void ACarPawn::DrivePad(){
    CancelBench();
    bControllerMenuOpen=false;
    bTraceOpen=false;
    bHistoryOpen=false;
    bSetupOpen=false;CircuitDriver=ECarCircuitDriver::Human;bOnCircuit=false;bReverse=false;
    ResetToTransform(FTransform(FRotator::ZeroRotator,FVector(-8000,0,15)));
    Movement()->SetHandbrakeInput(false);ApplyCameraView();
    EnableMenuInput();
}
void ACarPawn::SetupToggle(){if(bHistoryOpen){bHistoryOpen=false;bTraceOpen=false;SaveBenchHistorySelection();return;}if(bSetupOpen)DriveTrack();else OpenGarage();}
void ACarPawn::SelectCircuitDriver(ECarCircuitDriver Driver)
{
    if (Driver != ECarCircuitDriver::Human && (bSetupOpen || !bOnCircuit || bBenchRunning))
        DriveTrack();
    if (!bOnCircuit || CircuitDriver == Driver) return;
    CircuitDriver = Driver;
    ResetGhostAttempt(CurrentLapTime<.2f);
    LimitDriver = {};
    TargetSpeedKmh = 0;
    SetControls(0,0,0);
    if (IsAIDriving()) {
        Movement()->SetUseAutomaticGears(true);
        bControllerHandbrakeHeld = false;
        Movement()->SetHandbrakeInput(false);
    } else if (const auto* PC = Cast<APlayerController>(GetController())) {
        bControllerHandbrakeHeld = PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
        Movement()->SetHandbrakeInput(bControllerHandbrakeHeld || PC->IsInputKeyDown(EKeys::SpaceBar));
    }
    if (IsAIDriving() && bReverse) {
        bPedalReverse = bReverse = false;
        Movement()->SetTargetGear(1,true);
    }
}

void ACarPawn::ToggleAI(){
    SelectCircuitDriver(IsAIDriving() ? ECarCircuitDriver::Human : ECarCircuitDriver::Test);
}
void ACarPawn::ToggleLimitDriver(){
    SelectCircuitDriver(CircuitDriver==ECarCircuitDriver::Limit ? ECarCircuitDriver::Human : ECarCircuitDriver::Limit);
}
void ACarPawn::GarageAction(FName Action){
    FString S=Action.ToString();
    if(bHistoryOpen){
        if(S.StartsWith(TEXT("HistoryRow")))SelectBenchHistory(FCString::Atoi(*S.Mid(10))-BenchHistorySelection);
        else if(S==TEXT("History"))ToggleBenchHistory();else if(S==TEXT("HistoryPin"))PinBenchReference();
        else if(S==TEXT("HistoryFilter"))ToggleBenchHistoryFilter();else if(S==TEXT("HistoryLoad"))LoadSelectedBenchSetup();
        else if(S==TEXT("Trace"))ToggleBenchTrace();else if(S==TEXT("TracePrev"))SelectBenchHistory(-1);else if(S==TEXT("TraceNext"))SelectBenchHistory(1);
        else if(S==TEXT("TraceRaw"))ToggleTraceRaw();else if(S==TEXT("TraceCorner"))NextSetupSlot();
        else if(S==TEXT("TraceLeft"))MoveTraceCursor(-1);else if(S==TEXT("TraceRight"))MoveTraceCursor(1);
        return;
    }
    if(S.StartsWith(TEXT("Dec"))||S.StartsWith(TEXT("Inc"))){SetupRow=FCString::Atoi(*S.Mid(3));AdjustSetup(S.StartsWith(TEXT("Inc"))?1:-1);return;}
    if(S==TEXT("HillProfile")){
        bRaceHill=!bRaceHill;
        GarageMessage=bRaceHill ? TEXT("Hill Climb Car   /   670 hp, 9500 RPM, race AWD and aero. Garage torque applies to Lab only.")
                                : TEXT("Hill Lab   /   Garage engine, original hill handling and separate best time.");
        return;
    }
    if(S==TEXT("Save"))SaveSetup();else if(S==TEXT("Load"))LoadSetup();else if(S==TEXT("Slot"))NextSetupSlot();
    else if(S==TEXT("Baseline"))RestoreBaseline();else if(S==TEXT("Human"))DriveTrack();else if(S==TEXT("AI"))ToggleAI();
    else if(S==TEXT("Limit"))SelectCircuitDriver(ECarCircuitDriver::Limit);
    else if(S==TEXT("HillChase"))DriveHillClimbInView(ECarDriveView::Chase);
    else if(S==TEXT("HillCockpit"))DriveHillClimbInView(ECarDriveView::Cockpit);
    else if(S==TEXT("Pad"))DrivePad();else if(S==TEXT("Export"))ExportDesignRequest();
    else if(S==TEXT("Tour"))StartTour();
    else if(S==TEXT("SkidCompare"))StartSkidComparison();
    else if(S==TEXT("WheelReplay"))StartWheelReplay();
    else if(S==TEXT("SpringCompare"))StartSpringComparison();
    else if(S==TEXT("Bench"))StartBench();
    else if(S==TEXT("BumpTest"))StartBumpTest();
    else if(S==TEXT("SmoothTest"))StartSmoothBumpTest();
    else if(S==TEXT("SkidpadTest"))StartSkidpadTest();
    else if(S==TEXT("History"))ToggleBenchHistory();
    else if(S==TEXT("HistoryPin"))PinBenchReference();
}
void ACarPawn::MenuAction(FName Action){
    bControllerMenuOpen=false;
    if(Action==TEXT("MenuExit")){
        CancelBench();SaveBenchHistorySelection();
        UKismetSystemLibrary::QuitGame(this,Cast<APlayerController>(GetController()),EQuitPreference::Quit,false);
        return;
    }
    if(Action==TEXT("MenuHill")){DriveHillClimb();return;}
    if(Action==TEXT("MenuCockpit")){
        if(IsHumanDriving())ToggleCockpit();
        else DriveHillClimbInView(ECarDriveView::Cockpit);
        return;
    }
    if(Action==TEXT("MenuTires")){ToggleWheelTelemetry();return;}
    if(Action==TEXT("MenuHistory")){
        if(!bHistoryOpen)ToggleBenchHistory();else if(bTraceOpen)ToggleBenchTrace();
        return;
    }
    if(Action==TEXT("MenuGarage")){
        if(!bSetupOpen||bHistoryOpen)OpenGarage();
    }else if(Action==TEXT("MenuCircuit")){
        if(bSetupOpen||!bOnCircuit||bBenchRunning)DriveTrack();
        else if(IsAIDriving())SelectCircuitDriver(ECarCircuitDriver::Human);
    }else if(Action==TEXT("MenuAI")){
        SelectCircuitDriver(ECarCircuitDriver::Test);
    }else if(Action==TEXT("MenuLimit")){
        SelectCircuitDriver(ECarCircuitDriver::Limit);
    }else if(Action==TEXT("MenuPad")){
        if(bSetupOpen||bOnCircuit||HillCourse||bBenchRunning)DrivePad();
    }
}
void ACarPawn::ExportDesignRequest(){
    if(bHistoryOpen)return;
    FString ReferenceText;TSharedPtr<FJsonObject> Reference;
    const FString Source=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("../../assets/source/wrx_midnight_manifest.json"));
    if(!FFileHelper::LoadFileToString(ReferenceText,*Source)||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReferenceText),Reference)){
        GarageMessage=TEXT("The source hardpoint manifest could not be read.");return;
    }
    auto Request=MakeShared<FJsonObject>();Request->SetNumberField(TEXT("schema_version"),1);
    Request->SetStringField(TEXT("kind"),TEXT("suspension_design_request"));Request->SetObjectField(TEXT("current_setup"),SetupJson());
    Request->SetObjectField(TEXT("reference_geometry"),Reference);
    Request->SetStringField(TEXT("status"),TEXT("Estimated reference hardpoints. Geometry edits do not yet update the physics model."));
    auto Part=MakeShared<FJsonObject>();Part->SetStringField(TEXT("id"),TEXT("front_lower_arm_FL"));
    Part->SetStringField(TEXT("blender_node"),TEXT("LowerArm_FL_0"));
    Part->SetField(TEXT("mass_kg"),MakeShared<FJsonValueNull>());
    Part->SetField(TEXT("material_yield_strength_pa"),MakeShared<FJsonValueNull>());
    Part->SetField(TEXT("section_properties"),MakeShared<FJsonValueNull>());
    Part->SetStringField(TEXT("validation_status"),TEXT("unmeasured; no strength or failure solver active"));
    Request->SetArrayField(TEXT("component_contract_examples"),{MakeShared<FJsonValueObject>(Part)});
    FString Name=FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))+TEXT(".json");
    bool OK=WriteJson(FPaths::ProjectSavedDir()/TEXT("DesignRequests")/Name,Request);
    GarageMessage=OK?TEXT("Design request exported. Use the Blender bridge script to open it."):TEXT("Could not export the design request.");
}
