#include "CarRallyKit.h"
#include "CarVenues.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonSerializer.h"

namespace CarRallyKit
{
using FValues=TArray<TSharedPtr<FJsonValue>>;
static FString RootDir() { return FPaths::ProjectSavedDir()/TEXT("RallyKit"); }

static bool Read(const FString& File, const TCHAR* Field, FValues& Out)
{
    FString Json, Library;
    TSharedPtr<FJsonObject> Object;
    const FValues* Rows=nullptr;
    double Version=0;
    if (IFileManager::Get().FileSize(*File)>4194304 ||
        !FFileHelper::LoadFileToString(Json,*File) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Object) || !Object ||
        !Object->TryGetNumberField(TEXT("schema_version"),Version) || Version!=1 ||
        !Object->TryGetStringField(TEXT("library"),Library) || Library!=TEXT("rallykit") ||
        !Object->TryGetArrayField(Field,Rows)) return false;
    Out=*Rows;
    return true;
}

static bool ValidHash(const FString& Hash)
{
    if (Hash.Len()!=64) return false;
    for (TCHAR C : Hash) if (!FChar::IsHexDigit(C)) return false;
    return true;
}

static FString ModelFile(const FString& Hash)
{
    return RootDir()/TEXT("models")/(Hash+TEXT(".rkm"));
}

bool ReadModels(TMap<FString,FString>& Models)
{
    FValues Assets;
    if (!Read(RootDir()/TEXT("catalog.json"),TEXT("assets"),Assets) || Assets.Num()>256) return false;
    for (const auto& Value : Assets) {
        const TSharedPtr<FJsonObject>* Item=nullptr;
        FString Id, Hash;
        if (!Value->TryGetObject(Item) || !(*Item)->TryGetStringField(TEXT("id"),Id) ||
            !Id.StartsWith(TEXT("rallykit."),ESearchCase::CaseSensitive) || Id.Len()>72 || Models.Contains(Id) ||
            !(*Item)->TryGetStringField(TEXT("hash"),Hash) || !ValidHash(Hash)) return false;
        Models.Add(Id,Hash);
    }
    return true;
}

bool AppendPlacements(TArray<FCarRoute>& Routes)
{
    const FString File=RootDir()/TEXT("placements.json");
    if (!IFileManager::Get().FileExists(*File)) return true;
    FValues Groups;
    TMap<FString,FString> Models;
    if (!Read(File,TEXT("routes"),Groups) || Groups.Num()>Routes.Num() || !ReadModels(Models)) return false;
    // Validate the entire overlay before changing any base route.
    TMap<int32,TArray<FCarProp>> Pending;
    for (const auto& Value : Groups) {
        const TSharedPtr<FJsonObject>* Group=nullptr;
        FString Key, Error;
        if (!Value->TryGetObject(Group) || !(*Group)->TryGetStringField(TEXT("key"),Key)) return false;
        const int32 Index=Routes.IndexOfByPredicate([&](const FCarRoute& R){return R.Key==Key;});
        if (Index==INDEX_NONE || Pending.Contains(Index)) return false;
        const auto& Route=Routes[Index];
        auto& Props=Pending.Add(Index);
        if (!CarSharedAssets::ReadProps(**Group,Route.LengthM,Props,Error,&Models) ||
            Route.Objects.Num()+Props.Num()>512) return false;
        int64 Bytes=0;
        for (const auto& Prop : Props) {
            const int64 Size=IFileManager::Get().FileSize(*ModelFile(Prop.ModelHash));
            if (Size<12 || Size>5200012 || (Bytes+=Size)>64*1024*1024) return false;
        }
    }
    for (auto& Pair : Pending) Routes[Pair.Key].Objects.Append(MoveTemp(Pair.Value));
    return true;
}

// RKM1 files contain only vertex attributes and triangle indices. No external paths.
bool LoadSection(const FString& Hash, FProcMeshSection& Section)
{
    if (!ValidHash(Hash)) return false;
    const FString File=ModelFile(Hash);
    TArray<uint8> Data;
    if (IFileManager::Get().FileSize(*File)>5200012 || !FFileHelper::LoadFileToArray(Data,*File) ||
        Data.Num()<12 || FMemory::Memcmp(Data.GetData(),"RKM1",4)!=0) return false;
    auto Word=[&](int32 P) {
        uint32 N;
        FMemory::Memcpy(&N,Data.GetData()+P,4);
        return N;
    };
    const uint32 Count=Word(4), Indices=Word(8);
    if (!Count || Count>200000 || !Indices || Indices>300000 || Indices%3 ||
        12+20*Count+4*Indices!=uint32(Data.Num())) return false;
    Section.ProcVertexBuffer.Reserve(Count);
    int32 P=12;
    for (uint32 I=0; I<Count; ++I,P+=20) {
        auto& V=Section.ProcVertexBuffer.AddDefaulted_GetRef();
        for (int32 Axis=0; Axis<3; ++Axis) {
            float M;
            FMemory::Memcpy(&M,Data.GetData()+P+4*Axis,4);
            if (!(FMath::Abs(M)<=100.f)) return false;
            V.Position[Axis]=M*100.;
            V.Normal[Axis]=int8(Data[P+16+Axis]);
        }
        if (!V.Normal.Normalize()) return false;
        FVector Tangent, Bitangent;
        V.Normal.FindBestAxisVectors(Tangent,Bitangent);
        V.Tangent=FProcMeshTangent(Tangent,false);
        V.Color=FColor(Data[P+12],Data[P+13],Data[P+14]);
        Section.SectionLocalBox+=V.Position;
    }
    Section.ProcIndexBuffer.Reserve(Indices);
    for (; P<Data.Num(); P+=4) {
        const uint32 Index=Word(P);
        if (Index>=Count) return false;
        Section.ProcIndexBuffer.Add(Index);
    }
    return true;
}
}
