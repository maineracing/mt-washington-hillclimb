#pragma once

#include "CarLab.h"
#include "CarVenues.h"
#include "CarCone.h"
#include "Components/SplineComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

// Use the actual staged file and picker, including in headless packaged builds.
inline bool TestCarVenues(ACarPawn& Car, FJsonObject& Report)
{
    using Source=ECarRouteSource;
    const auto& Registry=FCarVenueRegistry::Get();
    bool Passed=true;
    auto Check=[&](const FString& Name, bool Ok) {
        Report.SetBoolField(Name,Ok);
        Passed &= Ok;
    };
    Check(TEXT("base_available"),Registry.Routes().Num()>=6);
    if (!Passed) return false;

    FString Json, Error;
    TSharedPtr<FJsonObject> Root;
    if (!FFileHelper::LoadFileToString(Json,*(FPaths::ProjectContentDir()/TEXT("Data/venues.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root)) return false;
    auto Venues=Root->GetArrayField(TEXT("venues"));
    FCarVenueRegistry Copy;
    auto Parse=[&]() {
        Root->SetArrayField(TEXT("venues"),Venues);
        FString Text;
        FJsonSerializer::Serialize(Root.ToSharedRef(),TJsonWriterFactory<>::Create(&Text));
        return FCarVenueRegistry::Parse(Text,Copy,Error);
    };
    Venues.Swap(0,1);
    Check(TEXT("reorder_keeps_shortcuts"),Parse() && Copy.Routes()[0].Key==Registry.Routes()[1].Key &&
        Copy.Base(Source::Circuit).Key==Registry.Base(Source::Circuit).Key);
    auto Extra=MakeShared<FJsonObject>();
    Extra->SetStringField(TEXT("id"),TEXT("test.extra"));
    Extra->SetStringField(TEXT("name"),TEXT("Extra Hill"));
    Extra->SetArrayField(TEXT("routes"),Venues[2]->AsObject()->GetArrayField(TEXT("routes")));
    Venues.Add(MakeShared<FJsonValueObject>(Extra));
    Check(TEXT("additional_map_keeps_base"),Parse() && Copy.IndexOf(TEXT("test.extra/summit-ascent"))==Registry.Routes().Num() &&
        Copy.Base(Source::Hill).Key==Registry.Base(Source::Hill).Key);
    Venues.Pop();
    const auto Mountain=Venues[2];
    Venues.RemoveAt(2);
    Check(TEXT("reject_missing_base"),!Parse());
    Venues.Insert(Mountain,2);
    const auto Duplicate=Venues[0];
    Venues.Add(Duplicate);
    Check(TEXT("reject_duplicate_atomically"),!Parse() && Copy.Routes().Num()==Registry.Routes().Num()+1);
    Venues.Pop();
    Root->SetNumberField(TEXT("schema_version"),2);
    Check(TEXT("reject_future_version"),!Parse());
    Root->SetNumberField(TEXT("schema_version"),1);
    const auto Route=Venues[0]->AsObject()->GetArrayField(TEXT("routes"))[0]->AsObject();
    auto BadAsset=MakeShared<FJsonObject>();
    BadAsset->SetStringField(TEXT("asset"),TEXT("unknown.cone"));
    BadAsset->SetNumberField(TEXT("station_m"),25);
    BadAsset->SetNumberField(TEXT("offset_m"),3);
    Route->SetArrayField(TEXT("objects"),{MakeShared<FJsonValueObject>(BadAsset)});
    Check(TEXT("reject_unknown_shared_asset"),!Parse());
    BadAsset->SetStringField(TEXT("asset"),TEXT("cone.orange"));
    BadAsset->SetNumberField(TEXT("station_m"),99999);
    Check(TEXT("reject_out_of_range_object"),!Parse());
    BadAsset->SetNumberField(TEXT("station_m"),25);
    Check(TEXT("valid_cone"),Parse());
    Route->SetNumberField(TEXT("soil_end_pct"),0);
    Check(TEXT("reject_invalid_surface_range"),!Parse());

    // Exercise real prop construction away from the driving lane. Leave the shipped layout untouched.
    TSharedPtr<FJsonObject> Library;
    if (!FFileHelper::LoadFileToString(Json,*(FPaths::ProjectContentDir()/TEXT("Data/shared-assets.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Library) || !Library) return false;
    TArray<FCarProp> Props;
    for (const auto& Entry : Library->GetArrayField(TEXT("assets"))) {
        const auto Item=Entry->AsObject();
        if (Item->GetStringField(TEXT("type"))!=TEXT("rally")) continue;
        FCarProp Prop;
        Prop.Asset=Item->GetStringField(TEXT("id"));
        Prop.StationM=Props.Num()*15.;
        Prop.OffsetM=4;
        Prop.YawDeg=25;
        Props.Add(Prop);
    }
    for (const auto Mobility : {EComponentMobility::Static,EComponentMobility::Movable}) {
        const FString Prefix=Mobility==EComponentMobility::Static ? TEXT("") : TEXT("movable.");
        AActor* Fixture=Car.GetWorld()->SpawnActor<AActor>();
        if (!Fixture) return false;
        auto* Origin=NewObject<USceneComponent>(Fixture);
        Fixture->SetRootComponent(Origin);
        Origin->SetMobility(Mobility);
        Origin->SetWorldLocation(FVector(0,0,-100000));
        Origin->RegisterComponent();
        CarSharedAssets::Place(Fixture,Props,1000,[](double M,double Offset) {
            return FTransform(FRotator(0,10,0),FVector(M*100.,Offset*100.,0));
        });
        TArray<UProceduralMeshComponent*> Meshes;
        TArray<UBoxComponent*> Bodies;
        Fixture->GetComponents(Meshes);
        Fixture->GetComponents(Bodies);
        Check(Prefix+TEXT("rally_prop_count"),Props.Num()>=15 && Props.Num()==Meshes.Num());
        Check(Prefix+TEXT("solid_rally_barriers"),Bodies.Num()==2);
        for (const auto& Prop : Props) {
            const FName Tag(*Prop.Asset);
            const auto* Found=Meshes.FindByPredicate([&](auto* M){return M->ComponentHasTag(Tag);});
            const auto* Body=Bodies.FindByPredicate([&](auto* B){return B->ComponentHasTag(Tag);});
            const bool Solid=Prop.Asset==TEXT("rally.hay-bale") || Prop.Asset==TEXT("rally.tire-wall");
            const auto* Section=Found ? (*Found)->GetProcMeshSection(0) : nullptr;
            Check(Prefix+Prop.Asset,Section && !Section->ProcIndexBuffer.IsEmpty() && (*Found)->IsRegistered() &&
                (*Found)->GetAttachParent()==Origin && (*Found)->GetMobility()==Mobility &&
                (*Found)->GetRelativeLocation().Equals(FVector(Prop.StationM*100.,400.,0),.01) &&
                FMath::IsNearlyEqual((*Found)->GetRelativeRotation().Yaw,35.,.01) &&
                (*Found)->GetCollisionEnabled()==ECollisionEnabled::NoCollision &&
                (Solid ? Body && (*Body)->IsRegistered() && (*Body)->GetAttachParent()==*Found &&
                    (*Body)->GetCollisionResponseToChannel(ECC_Vehicle)==ECR_Block : !Body));
        }
        Fixture->Destroy();
    }

    Car.OpenGarage();
    for (Source Target : {Source::Circuit,Source::Rally,Source::Hill,Source::Lab,Source::Summer,Source::Winter}) {
        const auto& Spec=Registry.Base(Target);
        const int32 Index=Registry.IndexOf(Spec.Key);
        Car.OpenTracks();
        Car.QuickAction(FName(*FString::Printf(TEXT("QuickVenue%d"),Index)));
        Car.QuickAction(TEXT("QuickDrive"));
        bool Active=false;
        switch (Target) {
        case Source::Circuit: Active=Car.bOnCircuit && !Car.OnRally(); break;
        case Source::Rally: {
            Active=Car.OnRally() && Spec.ControlPointsM.Num()==26;
            if (Active) {
                TArray<UCarCone*> Cones;
                Car.CircuitRoute()->GetOwner()->GetComponents(Cones);
                int32 Expected=0;
                for (const auto& Object : Spec.Objects)
                    if (CarSharedAssets::IsCone(Object.Asset)) ++Expected;
                Check(TEXT("registered_rally_cones"),Cones.Num()==Expected);
                TArray<UProceduralMeshComponent*> Scene;
                Car.CircuitRoute()->GetOwner()->GetComponents(Scene);
                int32 Imported=0, ExpectedImported=0;
                for (const auto& Object : Spec.Objects) {
                    if (Object.ModelHash.IsEmpty()) continue;
                    ++ExpectedImported;
                    const FName Tag(*Object.Asset);
                    auto* Match=Scene.FindByPredicate([&](auto* M){return M->ComponentHasTag(Tag);});
                    if (!Match) continue;
                    auto* Mesh=*Match;
                    Scene.RemoveSingleSwap(Mesh);
                    const auto* Section=Mesh->GetProcMeshSection(0);
                    if (Mesh->IsRegistered() && Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision &&
                        Section && !Section->ProcIndexBuffer.IsEmpty()) ++Imported;
                }
                Report.SetNumberField(TEXT("rallykit_models"),Imported);
                Check(TEXT("rallykit_placements"),Imported==ExpectedImported);
                Report.SetNumberField(TEXT("rally_cones"),Cones.Num());
                Check(TEXT("shared_mesh_available"),CarSharedAssets::LoadMesh(TEXT("road.edge-post"))!=nullptr);
            }
            break;
        }
        case Source::RallyStage: return false; // No base binding for external packs.
        case Source::Hill: Active=Car.HillCourse && Car.HillRouteKey==Spec.Key; break;
        case Source::Lab: Active=!Car.bOnCircuit && !Car.bDirtPad && !Car.HillCourse; break;
        case Source::Summer: Active=Car.bDirtPad && !Car.OnSnow(); break;
        case Source::Winter: Active=Car.OnSnow(); break;
        }
        Check(Spec.Key,Active && !Car.bSetupOpen && Car.QuickPage==ACarPawn::EQuickPage::Closed);
        if (!Active) return false;
        Car.OpenTracks();
        Check(Spec.Key+TEXT("_selected"),Car.TrackChoice==Index);
        if (Target==Source::Hill) {
            Car.Hill.Time=12.;
            Car.QuickAction(TEXT("QuickDrive"));
            Check(TEXT("hill_resume"),Car.HillCourse && Car.Hill.Time==12.);
        } else Car.CloseQuickMenu();
    }
    return Passed;
}
