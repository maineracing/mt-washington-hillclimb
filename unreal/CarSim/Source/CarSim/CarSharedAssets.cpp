#include "CarSharedAssets.h"
#include "CarCone.h"
#include "CarRallyProps.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace CarSharedAssets
{
struct FDefinition
{
    FString Mesh;
    bool bRallyProp=false;
    FColor Color=FColor::White;
};

using FCatalog=TMap<FString,FDefinition>;

static bool ReadCatalog(FCatalog& Out)
{
    FString Text;
    TSharedPtr<FJsonObject> Root;
    const TArray<TSharedPtr<FJsonValue>>* Assets=nullptr;
    double Version=0;
    if (!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/shared-assets.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root) || !Root ||
        !Root->TryGetNumberField(TEXT("schema_version"),Version) || Version!=1 ||
        !Root->TryGetArrayField(TEXT("assets"),Assets) || Assets->IsEmpty()) return false;
    for (const auto& Value : *Assets) {
        const TSharedPtr<FJsonObject>* Entry=nullptr;
        FString Id, Type;
        if (!Value->TryGetObject(Entry) || !(*Entry)->TryGetStringField(TEXT("id"),Id) ||
            Id.IsEmpty() || Out.Contains(Id) || !(*Entry)->TryGetStringField(TEXT("type"),Type)) return false;
        FDefinition Def;
        if (Type==TEXT("cone")) {
            FString Hex;
            if (!(*Entry)->TryGetStringField(TEXT("color"),Hex) || Hex.Len()!=6) return false;
            for (TCHAR C : Hex) if (!FChar::IsHexDigit(C)) return false;
            Def.Color=FColor::FromHex(Hex);
        } else if (Type==TEXT("rally")) {
            if (!Id.StartsWith(TEXT("rally."))) return false;
            Def.bRallyProp=true;
        } else if (Type==TEXT("mesh")) {
            if (!(*Entry)->TryGetStringField(TEXT("mesh"),Def.Mesh) || !Def.Mesh.StartsWith(TEXT("/Game/")) ||
                !FPackageName::IsValidLongPackageName(Def.Mesh)) return false;
        } else return false;
        Out.Add(Id,MoveTemp(Def));
    }
    return true;
}

static const FCatalog& Catalog()
{
    static const FCatalog Data=[] {
        FCatalog Result;
        if (!ReadCatalog(Result)) {
            UE_LOG(LogTemp,Error,TEXT("Missing or invalid Data/shared-assets.json"));
            Result.Reset();
        }
        return Result;
    }();
    return Data;
}

bool IsCone(const FString& Id)
{
    const auto* Def=Catalog().Find(Id);
    return Def && !Def->bRallyProp && Def->Mesh.IsEmpty();
}

UStaticMesh* LoadMesh(const FString& Id)
{
    const auto* Def=Catalog().Find(Id);
    if (!Def || Def->Mesh.IsEmpty()) return nullptr;
    const FString Path=Def->Mesh+TEXT(".")+FPackageName::GetShortName(Def->Mesh);
    return LoadObject<UStaticMesh>(nullptr,*Path);
}

bool ReadProps(const FJsonObject& Object, double LengthM, TArray<FCarProp>& Out, FString& Error,
    const TMap<FString,FString>* OptionalModels)
{
    const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
    Error=TEXT("Expected at most 512 objects on a measured route");
    if (LengthM<=0 || !Object.TryGetArrayField(TEXT("objects"),Values) || Values->Num()>512) return false;
    for (const auto& Value : *Values) {
        const TSharedPtr<FJsonObject>* Entry=nullptr;
        FCarProp Prop;
        Error=FString::Printf(TEXT("Invalid object %d"),Out.Num()+1);
        if (!Value->TryGetObject(Entry) || !(*Entry)->TryGetStringField(TEXT("asset"),Prop.Asset)) return false;
        if (OptionalModels) {
            const FString* Hash=OptionalModels->Find(Prop.Asset);
            if (!Hash || Catalog().Contains(Prop.Asset)) return false;
            Prop.ModelHash=*Hash;
        } else if (!Catalog().Contains(Prop.Asset)) {
            Error=TEXT("Unknown shared asset ")+Prop.Asset;
            return false;
        }
        auto Read=[&](FStringView Name, double& Field, double Min, double Max, bool Optional=false) {
            if (Optional && !(*Entry)->HasField(Name)) return true;
            return (*Entry)->HasTypedField<EJson::Number>(Name) && (*Entry)->TryGetNumberField(Name,Field) &&
                Field>=Min && Field<=Max;
        };
        if (!Read(TEXT("station_m"),Prop.StationM,0,LengthM) || !Read(TEXT("offset_m"),Prop.OffsetM,-100,100) ||
            !Read(TEXT("height_m"),Prop.HeightM,-20,20,true) || !Read(TEXT("yaw_deg"),Prop.YawDeg,-180,180,true)) return false;
        Out.Add(MoveTemp(Prop));
    }
    return true;
}

void Place(AActor* Owner, const TArray<FCarProp>& Props, double ActualLengthM,
    TFunctionRef<FTransform(double,double)> Sample)
{
    TMap<FString,UInstancedStaticMeshComponent*> Groups;
    for (const auto& Prop : Props) {
        if (Prop.StationM>ActualLengthM) {
            UE_LOG(LogTemp,Warning,TEXT("Skipping %s beyond the measured route at %.2f m"),*Prop.Asset,Prop.StationM);
            continue;
        }
        const auto* Def=Catalog().Find(Prop.Asset);
        if (!Def && Prop.ModelHash.IsEmpty()) continue;
        FTransform Local=Sample(Prop.StationM,Prop.OffsetM);
        Local.AddToTranslation(FVector(0,0,Prop.HeightM*100.));
        Local.SetRotation(FRotator(0,Local.Rotator().Yaw+Prop.YawDeg,0).Quaternion());
        if (!Prop.ModelHash.IsEmpty() || Def->bRallyProp) {
            if (!CarRallyProps::Place(Owner,Prop.Asset,Local,Prop.ModelHash))
                UE_LOG(LogTemp,Warning,TEXT("Unable to place %s. Check model files and M_Color."),*Prop.Asset);
            continue;
        }
        if (Def->Mesh.IsEmpty()) {
            UCarCone::Place(Owner,Owner->GetActorTransform().TransformPosition(Local.GetLocation()),Def->Color);
            continue;
        }
        auto*& Group=Groups.FindOrAdd(Prop.Asset);
        if (!Group) {
            auto* Asset=LoadMesh(Prop.Asset);
            if (!Asset) {
                UE_LOG(LogTemp,Warning,TEXT("Shared mesh %s missing at %s"),*Prop.Asset,*Def->Mesh);
                continue;
            }
            Group=NewObject<UInstancedStaticMeshComponent>(Owner);
            Group->SetupAttachment(Owner->GetRootComponent());
            Group->SetMobility(Owner->GetRootComponent()->GetMobility());
            Group->SetStaticMesh(Asset);
            Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetGenerateOverlapEvents(false);
            Group->SetCanEverAffectNavigation(false);
        }
        Group->AddInstance(Local);
    }
    for (auto& Pair : Groups) if (Pair.Value) Pair.Value->RegisterComponent();
}
}
