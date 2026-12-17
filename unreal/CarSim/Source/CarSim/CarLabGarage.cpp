#include "CarLab.h"
#include "CarSettingsFile.h"
#include "CarVenues.h"
#include "MiniRallyRoad.h"
#include "CarPresets.h"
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
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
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
    {TEXT("engine_torque_nm"),TEXT("Lab engine torque"),TEXT("Nm"),&ACarPawn::EngineTorqueNm,50,900,25,0},
    {TEXT("front_brake_nm"),TEXT("Front brake / wheel"),TEXT("Nm"),&ACarPawn::FrontBrakeTorqueNm,200,3000,100,0},
    {TEXT("rear_brake_nm"),TEXT("Rear brake / wheel"),TEXT("Nm"),&ACarPawn::RearBrakeTorqueNm,200,3000,100,0},
    {TEXT("brake_bias_front_pct"),TEXT("Brake bias F / R"),TEXT("%"),&ACarPawn::FrontBiasPct,35,80,1,0}
};
static_assert(UE_ARRAY_COUNT(Fields)==ACarPawn::SetupCount);
FString SetupFolder(){
    FString Test;
    if(FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test))
        return FPaths::ProjectSavedDir()/TEXT("Tests/Setups");
    // Use the packaged game's per-user folder in the editor too. Honor
    // explicit Unreal user directories (including isolated test profiles).
    if(FPaths::ShouldSaveToUserDir())return FPaths::ProjectSavedDir()/TEXT("Setups");
    return FPaths::Combine(FPlatformProcess::UserSettingsDir(),FApp::GetProjectName(),TEXT("Saved/Setups"));
}
FString SlotPath(int Slot,bool ForWrite=false){
    const FString File=FString::Printf(TEXT("Setup_%d.json"),Slot+1);
    const FString Path=SetupFolder()/File;
    FString Test;
    if(!ForWrite && !IFileManager::Get().FileExists(*Path) &&
        !FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test) && !FPaths::ShouldSaveToUserDir()){
        // Old editor saves remain readable until the slot is saved again.
        return FPaths::ProjectSavedDir()/TEXT("Setups")/File;
    }
    return Path;
}
TSharedPtr<FJsonObject> ReadJson(const FString& Path){
    FString Text;
    TSharedPtr<FJsonObject> File;
    if(!FFileHelper::LoadFileToString(Text,*Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),File))
        return nullptr;
    return File;
}
FString CleanName(FString Name){
    Name.TrimStartAndEndInline();
    for(TCHAR& Ch:Name)if(FChar::IsControl(Ch))Ch=' ';
    // Avoid splitting a UTF-16 surrogate pair at the display limit.
    return Name.Left(Name.Len()>30 && Name[29]>=0xD800 && Name[29]<=0xDBFF ? 29 : 30);
}
FString SavedName(const FJsonObject& Object){
    FString Name;
    Object.TryGetStringField(TEXT("setup_name"),Name);
    return CleanName(Name);
}
FString DefaultTitle(const TCHAR* Model,ECarTire Tires,EDirtBalance Balance){
    return FString::Printf(TEXT("%s / %s / %s"),Model,
        CarTires::Name(Tires),CarTires::BalanceName(Balance));
}
bool ReadProfile(const FJsonObject& O,EDirtBalance& Balance,bool& Race,ERoadCar* Variant=nullptr) {
    Balance=EDirtBalance::Sport;
    if(O.HasField(TEXT("car"))) {
        FString Model;
        if(!O.TryGetStringField(TEXT("car"),Model))return false;
        ERoadCar Parsed=ERoadCar::Midnight;
        if(Model==RoadCars::Name(ERoadCar::Street))Parsed=ERoadCar::Street;
        else if(Model==RoadCars::Name(ERoadCar::Rally))Parsed=ERoadCar::Rally;
        else if(Model!=TEXT("670 HP") && Model!=TEXT("Lab"))return false;
        Race=Model!=TEXT("Lab");
        if(Variant)*Variant=Parsed;
    }
    if(!O.HasField(TEXT("dirt_balance")))return true;
    FString Name;
    if(!O.TryGetStringField(TEXT("dirt_balance"),Name))return false;
    for(auto Value:{EDirtBalance::Stable,EDirtBalance::Sport,EDirtBalance::Loose})
        if(Name==CarTires::BalanceName(Value)){Balance=Value;return true;}
    return false;
}
bool WriteJson(const FString& Path,TSharedRef<FJsonObject> Object){
    FString Data;auto Writer=TJsonWriterFactory<>::Create(&Data);
    if(!FJsonSerializer::Serialize(Object,Writer))return false;
    return CarSettings::Save(Path,Data);
}
bool ParseSetup(const TSharedPtr<FJsonObject>& O,TArray<float>& Parsed,FCarDriverAids& Aids,ECarTire& Tires){
    EDirtBalance Balance;bool Race=true;
    if(!O.IsValid() || !ReadProfile(*O,Balance,Race))return false;
    double Version=0;FString Geometry,Model;const TSharedPtr<FJsonObject>* Values=nullptr;
    if(!O->TryGetNumberField(TEXT("schema_version"),Version)||Version!=1||!O->TryGetStringField(TEXT("vehicle_geometry_revision"),Geometry)||Geometry!=TEXT("midnight-0.5.0")||!O->TryGetStringField(TEXT("physics_model"),Model)||Model!=TEXT("rigid_chassis_direct_wheel_springs_v1")||!O->TryGetObjectField(TEXT("parameters"),Values))return false;
    Parsed.Reset();
    for(const auto& F:Fields){
        double V=0;
        const bool Bias=F.Value==&ACarPawn::FrontBiasPct;
        // Legacy profiles have no bias override. Zero explicitly selects Auto.
        if((!Bias || (*Values)->HasField(F.Key)) && !(*Values)->TryGetNumberField(F.Key,V))return false;
        if(!(Bias && V==0) && (!FMath::IsFinite(V)||V<F.Min-1.e-5||V>F.Max+1.e-5))return false;
        Parsed.Add(float(V));
    }
    Tires=ECarTire::Racing;
    if (O->HasField(TEXT("tire_type"))) {
        FString Name;
        if (!O->TryGetStringField(TEXT("tire_type"),Name)) return false;
        int32 Index=0;
        while (Index<int32(ECarTire::Count) && Name!=CarTires::Name(ECarTire(Index))) ++Index;
        if (Index==int32(ECarTire::Count)) return false;
        Tires=ECarTire(Index);
    }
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
    if(FrontBiasPct && Row==13)return TEXT("Front brake base");
    if(FrontBiasPct && Row==14)return TEXT("Rear brake base");
    if (Row==TireTypeRow) return TEXT("Tire type");
    if (Row==BalanceRow) return TEXT("Dirt balance");
    if (Row==TractionRow) return TEXT("Traction control");
    if (Row==ABSRow) return TEXT("ABS");
    if (Row==EngineVolumeRow) return TEXT("Engine volume");
    if (Row==TireVolumeRow) return TEXT("Tire volume");
    return Fields[FMath::Clamp(Row,0,SetupCount-1)].Label;
}
FString ACarPawn::SetupValue(int Row) const {
    if(Row==BiasRow)return FrontBiasPct ? FString::Printf(TEXT("%.0f / %.0f %%"),FrontBiasPct,100.f-FrontBiasPct) : FString(TEXT("Auto"));
    if (Row==TireTypeRow) return CarTires::Name(TireType);
    if (Row==BalanceRow) return CarTires::BalanceName(DirtBalance);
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
// Only fields persisted by SetupJson count. Audio preferences are saved separately.
void ACarPawn::RememberSetup(){
    SavedSetupValues.Reset(SetupCount+6);
    for(const auto& Field:Fields)SavedSetupValues.Add(this->*Field.Value);
    SavedSetupValues.Add(float(TireType));
    SavedSetupValues.Add(float(DirtBalance));
    SavedSetupValues.Add(float(DriverAids.Traction));
    SavedSetupValues.Add(float(DriverAids.ABS));
    SavedSetupValues.Add(float(bRaceHill));
    SavedSetupValues.Add(float(RoadCar));
}

bool ACarPawn::SetupModified() const {
    if(SavedSetupValues.Num()!=SetupCount+6)return false;
    for(int I=0;I<SetupCount;++I)
        if(!FMath::IsNearlyEqual(this->*Fields[I].Value,SavedSetupValues[I],1.e-5f))return true;
    return SavedSetupValues[SetupCount]!=float(TireType) ||
        SavedSetupValues[SetupCount+1]!=float(DirtBalance) ||
        SavedSetupValues[SetupCount+2]!=float(DriverAids.Traction) ||
        SavedSetupValues[SetupCount+3]!=float(DriverAids.ABS) ||
        SavedSetupValues[SetupCount+4]!=float(bRaceHill) ||
        SavedSetupValues[SetupCount+5]!=float(RoadCar);
}

void ACarPawn::AdjustSetup(int Direction){
    if(!bSetupOpen)return;
    if (SetupRow<0 || SetupRow>=GarageRowCount) return;
    if(SetupRow==BiasRow) {
        const auto& F=Fields[BiasRow];
        const float Base=100.f*FrontBrakeTorqueNm/(FrontBrakeTorqueNm+RearBrakeTorqueNm*(bRaceHill?.8f:1.f));
        const float Next=(FrontBiasPct ? FrontBiasPct : FMath::Clamp(float(FMath::RoundToInt(Base)),F.Min+1,F.Max-1))+Direction;
        FrontBiasPct=Next<F.Min || Next>F.Max ? 0.f : Next;
        ResetCar();
        GarageMessage=TEXT("Brake bias redistributes pedal braking. Click the split to restore Auto. The handbrake stays rear-only.");
        return;
    }
    if (SetupRow==TireTypeRow)
    {
        constexpr int32 Count=int32(ECarTire::Count);
        TireType=ECarTire((int32(TireType)+Direction+Count)%Count);
        ResetCar();
        GarageMessage=FString::Printf(TEXT("%s tires fitted. Save the slot to keep this setting."),CarTires::Name(TireType));
        return;
    }
    if (SetupRow==BalanceRow) {
        DirtBalance=EDirtBalance(FMath::Clamp(int32(DirtBalance)+Direction,0,2));
        GarageMessage=TEXT("Dirt Pad and rally routes. Stable resists slides. Sport turns in faster. Loose gives more throttle rotation.");
        return;
    }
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
            TEXT("Auto uses High on road cars, front only in Hill Lab and Off on Circuit Lab and the pad.") :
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
    if(F.Value==&ACarPawn::VehicleMassKg || F.Value==&ACarPawn::FrontSpringRate || F.Value==&ACarPawn::RearSpringRate){
        const auto* PC=Cast<APlayerController>(GetController());
        if(PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift)))Direction*=5;
    }
    const float Next=FMath::Clamp(this->*F.Value+Direction*F.Step,F.Min,F.Max);
    if(Next==this->*F.Value)return;
    this->*F.Value=Next;
    ResetCar();GarageMessage=TEXT("Setup changed. Save the slot to keep this configuration.");
}
TSharedRef<FJsonObject> ACarPawn::SetupJson() const {
    auto O=MakeShared<FJsonObject>();auto Values=MakeShared<FJsonObject>();
    O->SetNumberField(TEXT("schema_version"),1);
    O->SetStringField(TEXT("vehicle_geometry_revision"),TEXT("midnight-0.5.0"));
    O->SetStringField(TEXT("physics_model"),TEXT("rigid_chassis_direct_wheel_springs_v1"));
    O->SetStringField(TEXT("tire_type"),CarTires::Name(TireType));
    O->SetStringField(TEXT("dirt_balance"),CarTires::BalanceName(DirtBalance));
    O->SetStringField(TEXT("car"),SelectedCarName());
    auto Aids=MakeShared<FJsonObject>();
    Aids->SetStringField(TEXT("traction_control"),FCarDriverAids::Label(DriverAids.Traction));
    Aids->SetStringField(TEXT("abs"),FCarDriverAids::Label(DriverAids.ABS));
    O->SetObjectField(TEXT("driver_aids"),Aids);
    for(const auto& F:Fields)Values->SetNumberField(F.Key,this->*F.Value);
    O->SetObjectField(TEXT("parameters"),Values);return O;
}
bool ACarPawn::SaveSetupFile(const FString& Path) const {return WriteJson(Path,SetupJson());}
bool ACarPawn::LoadSetupFile(const FString& Path){
    return LoadSetupJson(ReadJson(Path));
}
bool ACarPawn::IsSetupJsonValid(const TSharedPtr<FJsonObject>& O){TArray<float> Parsed;FCarDriverAids Aids;ECarTire Tires;return ParseSetup(O,Parsed,Aids,Tires);}
bool ACarPawn::LoadSetupJson(const TSharedPtr<FJsonObject>& O){
    TArray<float> Parsed;FCarDriverAids Aids;ECarTire Tires;if(!ParseSetup(O,Parsed,Aids,Tires))return false;
    // Commit only after the entire file has passed validation.
    const FString OldCar=SelectedCarName();
    SetupTitle=SavedName(*O);
    NamedSlot=INDEX_NONE;
    ReadProfile(*O,DirtBalance,bRaceHill,&RoadCar);
    DriverAids=Aids;
    TireType=Tires;
    for(int I=0;I<SetupCount;++I)this->*Fields[I].Value=Parsed[I];
    // BeginPlay applies the startup setup after loading it. Rebuilding Chaos
    // twice before the first physics tick can leave the transmission in neutral.
    if (HillCourse && OldCar!=SelectedCarName()) DriveHillClimb();
    else if (SetupRevision > 0) ResetCar();
    return true;
}
FString ACarPawn::DescribeSetupDifferences(const TSharedPtr<FJsonObject>& A,const TSharedPtr<FJsonObject>& B) const {
    TArray<float> Parsed;
    FCarDriverAids First,Second;
    ECarTire FirstTires,SecondTires;
    if(!ParseSetup(A,Parsed,First,FirstTires)||!ParseSetup(B,Parsed,Second,SecondTires))return TEXT("Setup data unavailable");
    const auto AV=A->GetObjectField(TEXT("parameters")),BV=B->GetObjectField(TEXT("parameters"));
    TArray<FString> Names;
    EDirtBalance ABalance,BBalance;
    bool ARace=bRaceHill,BRace=bRaceHill;
    ReadProfile(*A,ABalance,ARace); ReadProfile(*B,BBalance,BRace);
    FString AName=SelectedCarName(),BName=AName;
    A->TryGetStringField(TEXT("car"),AName);
    B->TryGetStringField(TEXT("car"),BName);
    if (AName!=BName) Names.Add(TEXT("Car"));
    if (ABalance!=BBalance) Names.Add(SetupName(BalanceRow));
    if (FirstTires!=SecondTires) Names.Add(SetupName(TireTypeRow));
    for(const auto& F:Fields) {
        double X=0,Y=0;
        AV->TryGetNumberField(F.Key,X); BV->TryGetNumberField(F.Key,Y);
        if(!FMath::IsNearlyEqual(X,Y,1.e-5))Names.Add(F.Label);
    }
    if (First.Traction!=Second.Traction) Names.Add(SetupName(TractionRow));
    if (First.ABS!=Second.ABS) Names.Add(SetupName(ABSRow));
    if(Names.IsEmpty())return TEXT("Identical setup parameters");
    FString Text;for(int I=0;I<FMath::Min(3,Names.Num());++I){if(I)Text+=TEXT(", ");Text+=Names[I];}
    if(Names.Num()>3)Text+=FString::Printf(TEXT(" +%d more"),Names.Num()-3);
    return Text;
}
void ACarPawn::LoadStartupSetup(){
    StartupSlot=INDEX_NONE;
    const auto Profile=ReadJson(SetupFolder()/TEXT("Garage.json"));
    double Slot=0,Version=0;
    if(!Profile || !Profile->TryGetNumberField(TEXT("schema_version"),Version) || Version!=1 ||
        !Profile->TryGetNumberField(TEXT("startup_slot"),Slot) ||
        !FMath::IsFinite(Slot) || Slot<1 || Slot>SlotCount || Slot!=int32(Slot))return;
    StartupSlot=int32(Slot)-1;
    if(!LoadSetupFile(SlotPath(StartupSlot))) {
        GarageMessage=TEXT("Startup setup missing or incompatible. Your current settings were kept.");
        return;
    }
    NamedSlot=SetupSlot=StartupSlot;
    GarageMessage=FString::Printf(TEXT("Startup slot %d    %s"),SetupSlot+1,*SetupTitle);
}

void ACarPawn::ToggleStartupSetup(){
    const bool Clear=StartupSlot==SetupSlot;
    if(!Clear && !IsSetupJsonValid(ReadJson(SlotPath(SetupSlot)))) {
        SlotMessage=TEXT("Save a setup here first.");
        return;
    }
    auto Profile=MakeShared<FJsonObject>();
    Profile->SetNumberField(TEXT("schema_version"),1);
    Profile->SetNumberField(TEXT("startup_slot"),Clear?0:SetupSlot+1);
    if(!WriteJson(SetupFolder()/TEXT("Garage.json"),Profile)) {
        SlotMessage=TEXT("Could not save the startup choice.");
        return;
    }
    StartupSlot=Clear?INDEX_NONE:SetupSlot;
    SlotMessage=Clear ? TEXT("Startup restored to factory settings.") :
        FString::Printf(TEXT("Slot %d will load when the game opens."),SetupSlot+1);
}

void ACarPawn::ShowSetupFolder(){
    const FString Dir=FPaths::ConvertRelativePathToFull(SetupFolder());
    if(!IFileManager::Get().MakeDirectory(*Dir,true)) {
        SlotMessage=TEXT("Could not open the setup folder.");
        return;
    }
    FPlatformProcess::ExploreFolder(*Dir);
}

void ACarPawn::RenameSetup(const FString& NewName){
    const FString Name=CleanName(NewName);
    if(Name.IsEmpty()){SlotMessage=TEXT("Enter a name for this setup.");return;}
    auto Saved=ReadJson(SlotPath(SetupSlot));
    if(!IsSetupJsonValid(Saved)){SlotMessage=TEXT("Save a setup here first.");return;}
    // Change metadata only. The live tuning may have unsaved changes.
    Saved->SetStringField(TEXT("setup_name"),Name);
    if(!WriteJson(SlotPath(SetupSlot,true),Saved.ToSharedRef())){SlotMessage=TEXT("Could not rename the setup.");return;}
    if(NamedSlot==SetupSlot)SetupTitle=Name;
    RefreshSlots();
    SlotMessage=TEXT("Setup renamed.");
}

void ACarPawn::RefreshSlots(){
    bConfirmSave=false;
    for(int I=0;I<SlotCount;++I) {
        SlotSummary[I].Reset(); SlotDetails[I].Reset();
        const FString Path=SlotPath(I);
        if(!IFileManager::Get().FileExists(*Path))continue;
        const auto O=ReadJson(Path);
        TArray<float> Values; FCarDriverAids Aids; ECarTire Tires=ECarTire::Racing;
        if(!ParseSetup(O,Values,Aids,Tires)) {
            SlotSummary[I]=TEXT("Incompatible file");
            continue;
        }
        EDirtBalance Balance;bool Race=bRaceHill;
        ERoadCar Variant=RoadCar;
        ReadProfile(*O,Balance,Race,&Variant);
        const TCHAR* Label=Race ? RoadCars::Name(Variant) : TEXT("Lab");
        SlotSummary[I]=SavedName(*O);
        if(SlotSummary[I].IsEmpty())SlotSummary[I]=DefaultTitle(Label,Tires,Balance);
        const FString Bias=Values[BiasRow] ? FString::Printf(TEXT("%.0f%% F"),Values[BiasRow]) : FString(TEXT("Auto"));
        SlotDetails[I]=FString::Printf(TEXT("%s   /   %s   /   %s   /   %s   /   TC %s"),
            O->HasField(TEXT("car"))?Label:TEXT("Current car"),
            CarTires::Name(Tires),CarTires::BalanceName(Balance),*Bias,FCarDriverAids::Label(Aids.Traction));
    }
}
void ACarPawn::SaveSetup(){
    if(bHistoryOpen || bBenchRunning)return;
    const FString Path=SlotPath(SetupSlot);
    const bool Occupied=IFileManager::Get().FileExists(*Path);
    const auto Destination=Occupied ? ReadJson(Path) : TSharedPtr<FJsonObject>();
    FString Name=Destination.IsValid() ? SavedName(*Destination) : FString();
    if(Name.IsEmpty()) {
        const bool Preset=NamedSlot==INDEX_NONE && !SetupTitle.IsEmpty();
        Name=Preset ? SetupTitle : DefaultTitle(SelectedCarName(),TireType,DirtBalance);
    }
    if(Occupied && (!bConfirmSave || ConfirmSlot!=SetupSlot || ConfirmTitle!=Name)) {
        if(QuickPage!=EQuickPage::Setups) OpenSetups();
        if(QuickPage==EQuickPage::Setups) {
            bConfirmSave=true;
            ConfirmSlot=SetupSlot;
            ConfirmTitle=Name;
            SlotMessage=FString::Printf(TEXT("Replace %d / %s? Press Save again."),SetupSlot+1,*Name);
        }
        return;
    }
    const auto Saved=SetupJson();
    Saved->SetStringField(TEXT("setup_name"),Name);
    const bool Written=WriteJson(SlotPath(SetupSlot,true),Saved);
    if(Written){NamedSlot=SetupSlot;SetupTitle=Name;RememberSetup();}
    SlotMessage=GarageMessage=Written?
        FString::Printf(TEXT("Saved slot %d    %s"),SetupSlot+1,*Name):TEXT("Could not save the setup.");
    RefreshSlots();
}
void ACarPawn::LoadSetup(){
    if(bHistoryOpen || bBenchRunning)return;
    bConfirmSave=false;
    const bool Loaded=LoadSetupFile(SlotPath(SetupSlot));
    if(Loaded){NamedSlot=SetupSlot;RememberSetup();}
    SlotMessage=GarageMessage=Loaded?FString::Printf(TEXT("Loaded setup %d."),SetupSlot+1):TEXT("Slot empty or incompatible. Current setup was kept.");
}
void ACarPawn::ApplyPreset(int32 Index){
    if(bHistoryOpen || bBenchRunning || Index<0 || Index>=CarPresets::Count)return;
    const auto& P=CarPresets::List[Index];
    SetupTitle=P.Name;
    NamedSlot=INDEX_NONE;
    SetCarDefaults();
    TireType=P.Tires;
    DirtBalance=P.Balance;
    DriverAids=P.Aids;
    FrontBiasPct=P.FrontBias;
    FrontSpringRate=P.FrontRate;
    RearSpringRate=P.RearRate;
    FrontDampingRatio=RearDampingRatio=P.Damping;
    SuspensionMaxRaiseCm=P.Bump;
    SuspensionMaxDropCm=P.Droop;
    MaxSteeringDeg=P.Steer;
    ResetCar();
    GarageMessage=FString::Printf(TEXT("%s applied. Saved slots are unchanged."),P.Name);
}
void ACarPawn::RestoreBaseline(){
    if(bHistoryOpen)return;
    SetupTitle.Reset();
    NamedSlot=INDEX_NONE;
    SetCarDefaults();
    ResetCar();GarageMessage=TEXT("Selected car restored. Saved slots and startup choice are unchanged.");
}

void ACarPawn::SetCarDefaults(){
    const auto* Baseline=GetDefault<ACarPawn>();
    for(const auto& F:Fields)this->*F.Value=Baseline->*F.Value;
    DriverAids=Baseline->DriverAids;
    TireType=Baseline->TireType;
    DirtBalance=Baseline->DirtBalance;
    if(!bRaceHill || RoadCar==ERoadCar::Midnight)return;
    const bool Stock=RoadCar==ERoadCar::Street;
    VehicleMassKg=Stock ? 1510.f : 1280.f;
    FrontWeightFraction=Stock ? .60f : .57f;
    CenterOfGravityHeightCm=Stock ? 53.f : 51.f;
    FrontSpringRate=Stock ? 39000.f : 48000.f;
    RearSpringRate=Stock ? 33000.f : 43000.f;
    FrontDampingRatio=RearDampingRatio=Stock ? .40f : .52f;
    SuspensionMaxRaiseCm=Stock ? 9.f : 13.f;
    SuspensionMaxDropCm=Stock ? 14.f : 17.f;
    FrontBrakeTorqueNm=Stock ? 1700.f : 1550.f;
    RearBrakeTorqueNm=Stock ? 1100.f : 1050.f;
    FrontBiasPct=Stock ? 66.f : 62.f;
    MaxSteeringDeg=Stock ? 33.f : 35.f;
    TireType=Stock ? ECarTire::Street : ECarTire::Dirt;
    DirtBalance=EDirtBalance::Stable;
    DriverAids={ECarAssist::High,ECarAssist::High};
}

void ACarPawn::CycleCar(){
    if(!bSetupOpen || bHistoryOpen || bBenchRunning)return;
    bConfirmSave=false;
    // Lab and Midnight originally shared their adjustable setup. Restore
    // that group intact when returning from the two independent builds.
    if(!bRaceHill) {
        bRaceHill=true;
    } else if(RoadCar==ERoadCar::Street) {
        RoadCar=ERoadCar::Midnight;
        bRaceHill=false;
        if(OriginalSetup) {
            OriginalSetup->SetStringField(TEXT("car"),TEXT("Lab"));
            LoadSetupJson(OriginalSetup);
            OriginalSetup.Reset();
        } else RestoreBaseline();
    } else {
        if(RoadCar==ERoadCar::Midnight) {
            OriginalSetup=SetupJson();
            OriginalSetup->SetStringField(TEXT("setup_name"),SetupTitle);
            RoadCar=ERoadCar::Rally;
        } else RoadCar=ERoadCar::Street;
        RestoreBaseline();
    }
    GarageMessage=RoadCar==ERoadCar::Street ?
        TEXT("Street  /  271 hp  /  2.4 turbo  /  6-speed AWD  /  Street tires") :
        RoadCar==ERoadCar::Rally ? TEXT("Rally 360  /  360 hp  /  6-speed AWD  /  Long travel and dirt tires") :
        bRaceHill ? TEXT("670 hp hill climber selected. Dynamics Pad always uses Lab.") :
                    TEXT("Lab selected at all venues. Click CAR again for the 670 hp car.");
}
void ACarPawn::ResetToTransform(const FTransform& Transform,bool DirtPad){
    if(HillCourse)LeaveHillClimb();
    bDirtPad=DirtPad;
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
    StartCircuit(false);
}
void ACarPawn::DriveRally(){
    if(Tour.Active || SpringComparison.Active || Study.Active())return;
    StartCircuit(true);
}
USplineComponent* ACarPawn::CircuitRoute() const {
    return OnRally() ? RallyRoute.Get() : LabTrack ? LabTrack->Route.Get() : nullptr;
}
void ACarPawn::StartCircuit(bool Rally){
    if(FCarVenueRegistry::Get().Routes().IsEmpty()){GarageMessage=TEXT("Tracks unavailable. Check Data/venues.json.");return;}
    CancelBench();
    bControllerMenuOpen=false;
    bTraceOpen=false;
    bHistoryOpen=false;
    if(!LabTrack){TActorIterator<ACarLabTrack> It(GetWorld());if(It)LabTrack=*It;}
    if(!LabTrack){GarageMessage=TEXT("Track route is missing. Rebuild the facility map.");return;}
    if(Rally && RallyRoute && MiniRallyRoad)MiniRallyRoad->Restore();
    if(Rally && !RallyRoute){
        RallyRoute=BuildRallyCourse();
        if(!RallyRoute){GarageMessage=TEXT("Could not load the rally surfaces.");return;}
    }
    if(Rally!=bRally)Ghost.Course=0;
    bRally=Rally;
    bSetupOpen=false;CircuitDriver=ECarCircuitDriver::Human;bOnCircuit=true;bReverse=false;
    FVector P=CircuitRoute()->GetLocationAtDistanceAlongSpline(0,ESplineCoordinateSpace::World);
    P.Z=Rally ? P.Z+15 : 15;
    FRotator R=CircuitRoute()->GetDirectionAtDistanceAlongSpline(0,ESplineCoordinateSpace::World).Rotation();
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
    if(Action==TEXT("BiasAuto")){FrontBiasPct=0;SetupRow=BiasRow;ResetCar();GarageMessage=TEXT("Automatic brake proportioning restored.");return;}
    if(bHistoryOpen){
        if(S.StartsWith(TEXT("HistoryRow")))SelectBenchHistory(FCString::Atoi(*S.Mid(10))-BenchHistorySelection);
        else if(S==TEXT("History"))ToggleBenchHistory();else if(S==TEXT("HistoryPin"))PinBenchReference();
        else if(S==TEXT("HistoryFilter"))ToggleBenchHistoryFilter();else if(S==TEXT("HistoryLoad"))LoadSelectedBenchSetup();
        else if(S==TEXT("Trace"))ToggleBenchTrace();else if(S==TEXT("TracePrev"))SelectBenchHistory(-1);else if(S==TEXT("TraceNext"))SelectBenchHistory(1);
        else if(S==TEXT("TraceRaw"))ToggleTraceRaw();else if(S==TEXT("TraceCorner"))NextSetupSlot();
        else if(S==TEXT("TraceLeft"))MoveTraceCursor(-1);else if(S==TEXT("TraceRight"))MoveTraceCursor(1);
        return;
    }
    if(S.StartsWith(TEXT("Tip"))){SetupRow=FMath::Clamp(FCString::Atoi(*S.Mid(3)),0,GarageRowCount-1);return;}
    if(S.StartsWith(TEXT("Dec"))||S.StartsWith(TEXT("Inc"))){SetupRow=FCString::Atoi(*S.Mid(3));AdjustSetup(S.StartsWith(TEXT("Inc"))?1:-1);return;}
    if(S.StartsWith(TEXT("FitTire"))){
        const int32 Index=FCString::Atoi(*S.Mid(7));
        if(Index<0 || Index>=int32(ECarTire::Count))return;
        SetupRow=TireTypeRow;
        if(Index!=int32(TireType))AdjustSetup(Index-int32(TireType));
        return;
    }
    if(S==TEXT("HillProfile")){
        CycleCar();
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
    if(Action==TEXT("MenuTracks")){OpenTracks();return;}
    if(Action==TEXT("MenuDirt") || Action==TEXT("MenuWinter")){
        const bool Winter=Action==TEXT("MenuWinter");
        if(!bDirtPad || bSurfaceSite || bWinterPad!=Winter)StartDirtPad(Winter);
        return;
    }
    if(Action==TEXT("MenuJump")){JumpStart();return;}
    if(Action==TEXT("MenuPresets")){OpenPresets();return;}
    if(Action==TEXT("MenuHelp")){OpenTracks();QuickAction(TEXT("QuickHelp"));return;}
    if(Action==TEXT("MenuSetups")){OpenSetups();return;}
    if(Action==TEXT("MenuControls")){OpenControls();return;}
    if(Action==TEXT("MenuTelemetry")){ReviewTelemetry();return;}
    if(Action==TEXT("MenuExit")){
        CancelBench();SaveBenchHistorySelection();
        UKismetSystemLibrary::QuitGame(this,Cast<APlayerController>(GetController()),EQuitPreference::Quit,false);
        return;
    }
    if(Action==TEXT("MenuHill")){DriveHillClimb();return;}
    if(Action==TEXT("MenuRallyStart")){DriveRally();return;}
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
    }else if(Action==TEXT("MenuCircuit")||Action==TEXT("MenuRally")){
        const bool Rally=Action==TEXT("MenuRally");
        if(bSetupOpen||!bOnCircuit||bBenchRunning||Rally!=bRally)StartCircuit(Rally);
        else if(IsAIDriving())SelectCircuitDriver(ECarCircuitDriver::Human);
    }else if(Action==TEXT("MenuAI")){
        SelectCircuitDriver(ECarCircuitDriver::Test);
    }else if(Action==TEXT("MenuLimit")){
        SelectCircuitDriver(ECarCircuitDriver::Limit);
    }else if(Action==TEXT("MenuPad")){
        if(bSetupOpen||bOnCircuit||HillCourse||bBenchRunning||bDirtPad)DrivePad();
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
