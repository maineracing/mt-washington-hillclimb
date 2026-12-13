#include "CarLab.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"

bool ACarPawn::ConfigureSmoothSpatialStudy(int32 Segments){
    if(!bTestMode||bBenchRunning||bSpatialRoadActive||(Segments!=32&&Segments!=64&&Segments!=128))return false;
    SpatialStudySegments=Segments;return true;
}

bool ACarPawn::ConfigureSmoothEntryPhase(int32 Quarter){
    if(!bTestMode||bBenchRunning||bSpatialRoadActive||SpatialStudySegments!=64||Quarter<0||Quarter>3||(ExperimentStudyHz!=120&&ExperimentStudyHz!=240&&ExperimentStudyHz!=480))return false;
    RoadEntryPhaseQuarter=Quarter;return true;
}

bool ACarPawn::ApplySmoothSpatialStudy(const TSharedPtr<FJsonObject>& Config,const FString& BaseDigest,FString& Reason){
    if(!bTestMode||bBenchRunning||bSpatialRoadActive||!SpatialStudySegments){Reason=TEXT("Spatial studies are batch-only and cannot replace an active road.");return false;}
    TArray<UStaticMesh*> Variants;
    TArray<UStaticMeshComponent*> Components;
    // Preflight every reference before changing any live component.
    for(int32 I=0;I<3;++I){
        const FString Path=FString::Printf(TEXT("/Game/VehicleLab/Track/Spatial/Segments%d/SM_SmoothBump_%d.SM_SmoothBump_%d"),SpatialStudySegments,I,I);
        auto* VariantMesh=LoadObject<UStaticMesh>(nullptr,*Path);UStaticMeshComponent* Component=nullptr;int32 Matches=0;
        const FName Tag(*FString::Printf(TEXT("VehicleLabSmoothBump_%d"),I));
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(Tag)){++Matches;Component=It->GetStaticMeshComponent();}
        if(!VariantMesh||Matches!=1||!Component||!Component->GetStaticMesh()){Reason=TEXT("Spatial variant assets or production references are missing.");return false;}
        Variants.Add(VariantMesh);Components.Add(Component);
    }
    bSpatialRoadActive=true;bSpatialRoadRestored=false;
    for(auto* C:Components){SpatialOriginalMeshes.Add(C->GetStaticMesh());SpatialComponents.Add(C);SpatialOriginalMobility.Add(int32(C->Mobility));SpatialOriginalLocations.Add(C->GetComponentLocation());}
    const double ShiftM=RoadEntryPhaseQuarter>=0?RoadEntryPhaseQuarter*.25*Config->GetNumberField(TEXT("target_speed_kmh"))/3.6*ExperimentStepSeconds:0;
    for(int32 I=0;I<3;++I){
        auto* C=Components[I];C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(Variants[I]);if(RoadEntryPhaseQuarter>=0)C->SetWorldLocation(SpatialOriginalLocations[I]+FVector(ShiftM*100,0,0));C->SetMobility(EComponentMobility::Type(SpatialOriginalMobility[I]));
        if(C->GetStaticMesh()!=Variants[I]||!C->GetComponentLocation().Equals(SpatialOriginalLocations[I]+FVector(ShiftM*100,0,0),1.e-6)){RestoreSmoothSpatialStudy();Reason=TEXT("Temporary spatial mesh substitution failed.");return false;}
    }
    Config->SetStringField(TEXT("revision"),FString::Printf(TEXT("raised_cosine_spatial_%d_1"),SpatialStudySegments));
    Config->SetNumberField(TEXT("collision_segments"),SpatialStudySegments);Config->SetBoolField(TEXT("spatial_collision_study"),true);
    Config->SetStringField(TEXT("base_course_digest_md5"),BaseDigest);
    if(RoadEntryPhaseQuarter>=0){
        Config->SetStringField(TEXT("revision"),FString::Printf(TEXT("raised_cosine_entry_phase_q%d_hz%d_1"),RoadEntryPhaseQuarter,ExperimentStudyHz));
        Config->SetBoolField(TEXT("road_entry_phase_study"),true);Config->SetNumberField(TEXT("road_entry_phase_quarter"),RoadEntryPhaseQuarter);Config->SetNumberField(TEXT("road_entry_shift_m"),ShiftM);
        Config->SetStringField(TEXT("road_entry_phase_reference"),TEXT("nominal_target_speed_times_study_step_times_quarter_over_four; bump_centers_only_v1"));
        for(const auto& Value:Config->GetArrayField(TEXT("bumps"))){auto B=Value->AsObject();B->SetNumberField(TEXT("center_x_m"),B->GetNumberField(TEXT("center_x_m"))+ShiftM);}
    }
    Reason=TEXT("Separate spatial-study meshes applied to unsaved process state.");return true;
}

void ACarPawn::RestoreSmoothSpatialStudy(){
    if(!bSpatialRoadActive)return;
    bool Restored=true;
    for(int32 I=0;I<SpatialComponents.Num();++I){
        auto* C=SpatialComponents[I].Get();
        if(!C||!SpatialOriginalMeshes.IsValidIndex(I)||!SpatialOriginalMobility.IsValidIndex(I)||!SpatialOriginalLocations.IsValidIndex(I)){Restored=false;continue;}
        C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(SpatialOriginalMeshes[I]);C->SetWorldLocation(SpatialOriginalLocations[I]);C->SetMobility(EComponentMobility::Type(SpatialOriginalMobility[I]));
        Restored&=C->GetStaticMesh()==SpatialOriginalMeshes[I]&&int32(C->Mobility)==SpatialOriginalMobility[I]&&C->GetComponentLocation().Equals(SpatialOriginalLocations[I],1.e-6);
    }
    bSpatialRoadRestored=Restored;bSpatialRoadActive=false;SpatialStudySegments=0;RoadEntryPhaseQuarter=-1;
    SpatialComponents.Reset();SpatialOriginalMeshes.Reset();SpatialOriginalMobility.Reset();SpatialOriginalLocations.Reset();
}
