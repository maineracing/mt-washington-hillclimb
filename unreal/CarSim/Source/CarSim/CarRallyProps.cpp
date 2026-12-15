#include "CarRallyProps.h"
#include "CarRallyKit.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonSerializer.h"

namespace CarRallyProps
{
struct FModel
{
    FProcMeshSection Section;
    FVector HalfExtent=FVector::ZeroVector;
};

using FValues=TArray<TSharedPtr<FJsonValue>>;

static bool Decode(const FJsonObject& Object, FModel& Model)
{
    const FValues* Faces=nullptr;
    if (!Object.TryGetArrayField(TEXT("faces"),Faces) || Faces->IsEmpty() || Faces->Num()>4096) return false;
    auto& Section=Model.Section;
    for (const auto& Value : *Faces) {
        // Flat triangles and quads, RGB followed by vertex coordinates in millimetres.
        const FValues* Row=nullptr;
        FString Hex;
        if (!Value->TryGetArray(Row) || (Row->Num()!=10 && Row->Num()!=13) ||
            !(*Row)[0]->TryGetString(Hex) || Hex.Len()!=6) return false;
        for (TCHAR C : Hex) if (!FChar::IsHexDigit(C)) return false;
        const FColor Color=FColor::FromHex(Hex);
        FVector P[4];
        const int32 Count=(Row->Num()-1)/3;
        for (int32 I=0; I<Count; ++I) {
            for (int32 Axis=0; Axis<3; ++Axis) {
                double Mm=0;
                if (!(*Row)[1+I*3+Axis]->TryGetNumber(Mm) || !(FMath::Abs(Mm)<=20000)) return false;
                P[I][Axis]=Mm*.1;
            }
        }
        const FVector Normal=FVector::CrossProduct(P[1]-P[0],P[2]-P[0]).GetSafeNormal();
        if (Normal.IsNearlyZero()) return false;
        const FProcMeshTangent Tangent((P[1]-P[0]).GetSafeNormal(),false);
        const uint32 Base=Section.ProcVertexBuffer.Num();
        for (int32 I=0; I<Count; ++I) {
            auto& Vertex=Section.ProcVertexBuffer.AddDefaulted_GetRef();
            Vertex.Position=P[I];
            Vertex.Normal=Normal;
            Vertex.Tangent=Tangent;
            Vertex.Color=Color;
            Section.SectionLocalBox+=P[I];
        }
        // Reverse the generator's winding for Unreal.
        Section.ProcIndexBuffer.Append({Base,Base+2,Base+1});
        if (Count==4) Section.ProcIndexBuffer.Append({Base,Base+3,Base+2});
    }
    if (Object.HasField(TEXT("collision"))) {
        const FValues* Size=nullptr;
        if (!Object.TryGetArrayField(TEXT("collision"),Size) || Size->Num()!=3) return false;
        for (int32 I=0; I<3; ++I) {
            double M=0;
            if (!(*Size)[I]->TryGetNumber(M) || !(M>0 && M<10)) return false;
            Model.HalfExtent[I]=M*50.;
        }
    }
    return true;
}

static const FModel* Find(const FString& Id)
{
    // Pure geometry is shared across worlds. Components belong to their course actor.
    static const auto Models=[] {
        TMap<FString,FModel> Result;
        FString Text;
        TSharedPtr<FJsonObject> Root;
        if (FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/rally-props.json"))) &&
            FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root) && Root) {
            for (const auto& Pair : Root->Values) {
                const TSharedPtr<FJsonObject>* Entry=nullptr;
                FModel Model;
                if (Pair.Value->TryGetObject(Entry) && Decode(**Entry,Model)) Result.Add(FString(*Pair.Key),MoveTemp(Model));
            }
        }
        return Result;
    }();
    return Models.Find(Id);
}

bool Place(AActor* Owner, const FString& Id, const FTransform& Local, const FString& ModelHash)
{
    FModel Imported;
    if (!ModelHash.IsEmpty() && !CarRallyKit::LoadSection(ModelHash,Imported.Section)) return false;
    const auto* Model=ModelHash.IsEmpty() ? Find(Id) : &Imported;
    if (!Model) return false;
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color"));
    if (!Paint) return false;
    auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
    Mesh->SetupAttachment(Owner->GetRootComponent());
    Mesh->SetMobility(Owner->GetRootComponent()->GetMobility());
    Mesh->SetRelativeTransform(Local);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->ComponentTags.Add(FName(*Id));
    Mesh->SetMaterial(0,Paint);
    Mesh->SetProcMeshSection(0,Model->Section);
    Mesh->RegisterComponent();
    if (!Model->HalfExtent.IsZero()) {
        auto* Body=NewObject<UBoxComponent>(Owner);
        Body->SetupAttachment(Mesh);
        Body->SetMobility(Mesh->GetMobility());
        Body->InitBoxExtent(Model->HalfExtent);
        Body->SetRelativeLocation(FVector(0,0,Model->HalfExtent.Z));
        Body->SetCollisionProfileName(TEXT("BlockAll"));
        Body->SetGenerateOverlapEvents(false);
        Body->SetCanEverAffectNavigation(false);
        Body->ComponentTags.Add(FName(*Id));
        Body->RegisterComponent();
    }
    return true;
}
}
