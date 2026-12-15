#include "CarVenues.h"
#include "CarRallyKit.h"
#include "CarRallyStage.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace CarVenues
{
using FArray = TArray<TSharedPtr<FJsonValue>>;
using ESource = ECarRouteSource;

struct FProvider
{
    const TCHAR* Name;
    ESource Source;
    const TCHAR* TopologyName;
    ECarTopology Topology;
    const TCHAR* DefaultKey;
};

// Stable identities for shortcuts, tests and legacy records. Order belongs to the manifest.
constexpr FProvider Providers[] = {
    {TEXT("lab-spline"), ESource::Circuit, TEXT("loop"), ECarTopology::Loop, TEXT("maineracing.circuit/handling")},
    {TEXT("terrain-spline"), ESource::Rally, TEXT("loop"), ECarTopology::Loop, TEXT("maineracing.mini-rally/forest")},
    {TEXT("hill-map"), ESource::Hill, TEXT("point-to-point"), ECarTopology::PointToPoint, TEXT("maineracing.mount-washington/summit-ascent")},
    {TEXT("lab-pad"), ESource::Lab, TEXT("open"), ECarTopology::Open, TEXT("maineracing.dynamics-pad/free-drive")},
    {TEXT("dirt-summer"), ESource::Summer, TEXT("open"), ECarTopology::Open, TEXT("maineracing.dirt-pad/summer")},
    {TEXT("dirt-winter"), ESource::Winter, TEXT("open"), ECarTopology::Open, TEXT("maineracing.dirt-pad/winter")}
};

bool ValidId(const FString& Id)
{
    if (Id.IsEmpty() || Id.Len()>64 || !FChar::IsLower(Id[0]) || Id.Contains(TEXT("..")) || Id.EndsWith(TEXT("."))) return false;
    for (TCHAR C : Id)
        if (!(C>='a' && C<='z') && !(C>='0' && C<='9') && C!='-' && C!='.') return false;
    return true;
}

bool Number(const FJsonObject& Obj, FStringView Name, double& Value)
{
    return Obj.HasTypedField<EJson::Number>(Name) && Obj.TryGetNumberField(Name,Value) && FMath::IsFinite(Value);
}

bool Pair(const FArray& Values, FVector2D& Point)
{
    return Values.Num()==2 && Values[0]->Type==EJson::Number && Values[1]->Type==EJson::Number &&
        Values[0]->TryGetNumber(Point.X) && Values[1]->TryGetNumber(Point.Y) && !Point.ContainsNaN();
}

bool ReadGeometry(const FJsonObject& Obj, FCarRoute& Route)
{
    FString Size=TEXT("OPEN TEST AREA");
    if (Route.Topology!=ECarTopology::Open) {
        if (!Number(Obj,TEXT("length_m"),Route.LengthM) || !(Route.LengthM>0 && Route.LengthM<=1000000)) return false;
        Size=Route.LengthM>=1000 ? FString::Printf(TEXT("%.1f KM"),Route.LengthM/1000.) :
            FString::Printf(TEXT("%.0f M"),Route.LengthM);
    } else if (Route.Source!=ESource::Lab) {
        const FArray* Area=nullptr;
        FVector2D Extent;
        if (!Obj.TryGetArrayField(TEXT("area_m"),Area) || !Pair(*Area,Extent) || Extent.X<=0 || Extent.Y<=0) return false;
        Size=FString::Printf(TEXT("%.0f x %.0f M"),Extent.X,Extent.Y);
    }
    Route.Summary=Size+TEXT("   /   ")+FString::Join(Route.Surfaces,TEXT(" + ")).ToUpper();

    if (Route.Topology==ECarTopology::Loop) {
        double Width;
        if (!Number(Obj,TEXT("timing_half_width_m"),Width) || !(Width>0 && Width<=100)) return false;
        Route.TimingHalfWidthM=float(Width);
    }
    if (Route.Source==ESource::Hill)
        return Obj.TryGetStringField(TEXT("map"),Route.Map) && Route.Map.StartsWith(TEXT("/Game/")) &&
            FPackageName::IsValidLongPackageName(Route.Map);

    if (Route.Source==ESource::Rally) {
        const FArray* Points=nullptr;
        double Start, End;
        if (!Number(Obj,TEXT("soil_start_pct"),Start) || !Number(Obj,TEXT("soil_end_pct"),End) ||
            !(0<Start && Start<End && End<100) || Start!=int32(Start) || End!=int32(End) ||
            !Obj.TryGetArrayField(TEXT("control_points_m"),Points) || Points->Num()<3 || Points->Num()>256) return false;
        Route.SoilStartPct=int32(Start);
        Route.SoilEndPct=int32(End);
        for (const auto& Value : *Points) {
            const FArray* XY=nullptr;
            FVector2D P;
            if (!Value->TryGetArray(XY) || !Pair(*XY,P) || Route.ControlPointsM.Contains(P) ||
                P.X < -240 || P.X > 370 || P.Y < -170 || P.Y > 350) return false;
            Route.ControlPointsM.Add(P);
        }
    }
    return true;
}
}

bool FCarVenueRegistry::Parse(const FString& Json, FCarVenueRegistry& Out, FString& Error)
{
    using namespace CarVenues;
    FCarVenueRegistry Result;
    TSharedPtr<FJsonObject> Root;
    const FArray* Venues=nullptr;
    double Version;
    Error=TEXT("Expected schema_version 1 and venues array");
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root) || !Root ||
        !Number(*Root,TEXT("schema_version"),Version) || Version!=1 ||
        !Root->TryGetArrayField(TEXT("venues"),Venues)) return false;

    TSet<FString> VenueIds;
    for (const auto& Venue : *Venues) {
        const TSharedPtr<FJsonObject>* V=nullptr;
        const FArray* Routes=nullptr;
        FString Id, Name;
        Error=TEXT("Invalid or duplicate venue");
        if (!Venue->TryGetObject(V) || !(*V)->TryGetStringField(TEXT("id"),Id) || !ValidId(Id) || VenueIds.Contains(Id) ||
            !(*V)->TryGetStringField(TEXT("name"),Name) || Name.TrimStartAndEnd().IsEmpty() ||
            !(*V)->TryGetArrayField(TEXT("routes"),Routes) || Routes->IsEmpty()) return false;
        VenueIds.Add(Id);
        for (const auto& Entry : *Routes) {
            const TSharedPtr<FJsonObject>* Object=nullptr;
            FString RouteId, Source, Topology, Label;
            const FArray* Surfaces=nullptr;
            Error=TEXT("Invalid route in ")+Id;
            if (!Entry->TryGetObject(Object) || !(*Object)->TryGetStringField(TEXT("id"),RouteId) || !ValidId(RouteId)) return false;
            const auto& Obj=**Object;
            FCarRoute Route;
            Route.Key=Id+TEXT("/")+RouteId;
            Error=TEXT("Invalid or duplicate route ")+Route.Key;
            if (Result.IndexOf(Route.Key)!=INDEX_NONE || !Obj.TryGetStringField(TEXT("source"),Source) ||
                !Obj.TryGetStringField(TEXT("topology"),Topology) || !Obj.TryGetStringField(TEXT("description"),Route.Description) ||
                Route.Description.TrimStartAndEnd().IsEmpty() || !Obj.TryGetArrayField(TEXT("surfaces"),Surfaces) || Surfaces->IsEmpty()) return false;
            if (Obj.HasField(TEXT("label")) && (!Obj.TryGetStringField(TEXT("label"),Label) ||
                Label.TrimStartAndEnd().IsEmpty())) return false;
            Route.Name=Label.IsEmpty() ? Name : Name+TEXT("   /   ")+Label;
            for (const auto& Surface : *Surfaces) {
                FString Value;
                if (Surface->Type!=EJson::String || !Surface->TryGetString(Value) || !ValidId(Value) || Route.Surfaces.Contains(Value)) return false;
                Route.Surfaces.Add(Value);
            }
            const FProvider* Provider=nullptr;
            for (const auto& P : Providers)
                if (Source==P.Name && Topology==P.TopologyName) Provider=&P;
            if (!Provider) return false;
            Route.Source=Provider->Source;
            Route.Topology=Provider->Topology;
            if (Route.Key==Provider->DefaultKey) Result.Defaults.Add(Route.Source,Result.Entries.Num());
            else if (Route.Source!=ESource::Hill) return false; // Single-instance facility actors.
            Error=TEXT("Invalid geometry for ")+Route.Key;
            if (!ReadGeometry(Obj,Route)) return false;
            if (Obj.HasField(TEXT("objects"))) {
                FString Problem;
                if (!CarSharedAssets::ReadProps(Obj,Route.LengthM,Route.Objects,Problem)) {
                    Error=Route.Key+TEXT(" / ")+Problem;
                    return false;
                }
            }
            Result.Entries.Add(MoveTemp(Route));
        }
    }
    for (const auto& P : Providers) {
        if (!Result.Defaults.Contains(P.Source)) {
            Error=FString(TEXT("Missing base route "))+P.DefaultKey;
            return false;
        }
    }
    Out=MoveTemp(Result);
    Error.Reset();
    return true;
}

const FCarVenueRegistry& FCarVenueRegistry::Get()
{
    static const FCarVenueRegistry Registry=[] {
        FCarVenueRegistry Result;
        FString Json, Error=TEXT("File missing");
        const FString Path=FPaths::ProjectContentDir()/TEXT("Data/venues.json");
        if (!FFileHelper::LoadFileToString(Json,*Path) || !Parse(Json,Result,Error)) {
            UE_LOG(LogTemp,Error,TEXT("Venue registry %s: %s"),*Path,*Error);
        } else {
            CarRallyStage::Discover(Result.Entries);
            if (!CarRallyKit::AppendPlacements(Result.Entries))
                UE_LOG(LogTemp,Warning,TEXT("Ignoring invalid or incomplete Saved/RallyKit placements."));
        }
        return Result;
    }();
    return Registry;
}

int32 FCarVenueRegistry::IndexOf(const FString& Key) const
{
    return Entries.IndexOfByPredicate([&](const FCarRoute& Route){ return Route.Key==Key; });
}

const FCarRoute& FCarVenueRegistry::Base(ECarRouteSource Source) const
{
    static const FCarRoute Empty;
    const auto* Index=Defaults.Find(Source);
    return Index ? Entries[*Index] : Empty;
}
