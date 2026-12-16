#include "CarSetupStudies.h"
#include "Engine/SkeletalMesh.h"
#include "CarLab.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

namespace
{
using EPhase=FSetupStudy::EPhase;
using EMode=FSetupStudy::EMode;

FString WheelFilmDirectory()
{
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("WheelReplay"));
}

bool CanStart(const ACarPawn& Car)
{
    return Car.GetController() && Car.bSetupOpen && !Car.bHistoryOpen && !Car.bBenchRunning
        && !Car.Tour.Active && !Car.SpringComparison.Active && !Car.Study.Active();
}

void ConfigureDisplayMesh(UPrimitiveComponent* Mesh)
{
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
}
}

void ACarPawn::StartSkidComparison()
{
    if(!CanStart(*this))return;
    Study={};
    Study.Mode=EMode::Skidpad;
    Study.OriginalRate=FrontSpringRate;
    SetPresentationInput(true);
    BeginStudyPass();
}

void ACarPawn::StartWheelReplay()
{
    if(!CanStart(*this))return;
    Study={};
    Study.Mode=EMode::Bumps;
    Study.Film=FParse::Param(FCommandLine::Get(),TEXT("CarWheelFilm"));
    Study.TravelCm=SuspensionMaxRaiseCm+SuspensionMaxDropCm;
    SetPresentationInput(true);
    BeginStudyPass();
}

void ACarPawn::BeginStudyPass()
{
    Study.Phase=EPhase::Running;
    if(Study.IsReplay()){
        StartBumpTest();
        if(bBenchRunning){
            for(const auto& Value:Bump.Config->GetArrayField(TEXT("bumps"))){
                const auto Obstacle=Value->AsObject();
                Study.BumpXcm.Add(100*Obstacle->GetNumberField(TEXT("center_x_m")));
                Study.HeightMm.Add(1000*Obstacle->GetNumberField(TEXT("height_m")));
            }
        }
    }else{
        FrontSpringRate=FSpringComparison::Rates[Study.Pass];
        StartSkidpadTest();
    }
    if(!bBenchRunning){
        Study.Phase=EPhase::Failed;
        Study.Status=GarageMessage;
        if(!Study.IsReplay()){FrontSpringRate=Study.OriginalRate;OpenGarage();}
        if(Study.Film)FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    Study.RunId=Bench.RunId;
}

void ACarPawn::RecordWheelFrame()
{
    if(Bump.Phase!=FBumpRunState::EPhase::Drive || Study.BumpXcm.IsEmpty())return;
    const FVector Hub=GetMesh()->GetSocketLocation(TEXT("wheel_FL"));
    if(Hub.X<Study.BumpXcm[0]-400 || Hub.X>Study.BumpXcm.Last()+600)return;
    const auto Reading=ReadCorner(0);
    if(!Reading.Valid)return;
    auto& Frame=Study.Frames.AddDefaulted_GetRef();
    Frame.Time=Bench.TotalTime;
    Frame.Body=GetMesh()->GetComponentTransform();
    Frame.Bones=GetMesh()->GetBoneSpaceTransforms();
    Frame.RoadAngle=RoadWheelAngle();
    Frame.Hub=Hub;
    Frame.Contact=Reading.InContact;
    Frame.LoadN=Reading.LoadN;
    Frame.CompressionCm=Reading.CompressionCm;
    Frame.SpeedKmh=GetVelocity().Size2D()*.036;
    Study.MaxLoadN=FMath::Max(Study.MaxLoadN,Frame.LoadN);
}

void ACarPawn::CreateReplayModel()
{
    // A display-only copy lets the real car return to the garage after its run.
    ReplayBody=NewObject<UPoseableMeshComponent>(this);
    ConfigureDisplayMesh(ReplayBody);
    ReplayBody->SetSkinnedAssetAndUpdate(GetMesh()->GetSkeletalMeshAsset());
    ReplayBody->RegisterComponent();
    for(int32 LOD=0;LOD<GetMesh()->GetNumLODs();++LOD)
        for(int32 Slot=0;Slot<GetMesh()->GetNumMaterials();++Slot)
            if(!GetMesh()->IsMaterialSectionShown(Slot,LOD))
                ReplayBody->ShowMaterialSection(Slot,INDEX_NONE,false,LOD);

    ReplayShell=NewObject<UStaticMeshComponent>(this);
    ConfigureDisplayMesh(ReplayShell);
    ReplayShell->SetupAttachment(ReplayBody);
    ReplayShell->SetStaticMesh(Exterior->GetStaticMesh());
    ReplayShell->RegisterComponent();
    ReplayHardware=NewObject<USkeletalMeshComponent>(this);
    ConfigureDisplayMesh(ReplayHardware);
    ReplayHardware->SetupAttachment(ReplayBody);
    ReplayHardware->SetSkeletalMesh(WheelHardware->GetSkeletalMeshAsset());
    ReplayHardware->RegisterComponent();
    ReplayHardware->SetLeaderPoseComponent(ReplayBody);
    DriverBody->AttachToComponent(ReplayBody,FAttachmentTransformRules::KeepRelativeTransform);
    DriverBody->SetVisibility(true,true);
}

void ACarPawn::DisplayWheelFrame(int32 Index)
{
    if(!ReplayBody || !Study.Frames.IsValidIndex(Index))return;
    Study.Frame=Index;
    const auto& Frame=Study.Frames[Index];
    ReplayBody->SetWorldTransform(Frame.Body);
    PoseDriver(Frame.RoadAngle);
    ReplayBody->BoneSpaceTransforms=Frame.Bones;
    ReplayBody->MarkRefreshTransformDirty();
    ReplayBody->RefreshBoneTransforms();
}

void ACarPawn::ToggleReplayPause()
{
    if(Study.Phase!=EPhase::Playback)return;
    if(Study.Frame==Study.Frames.Num()-1){RestartWheelReplay();return;}
    Study.Paused=!Study.Paused;
}

void ACarPawn::RestartWheelReplay()
{
    if(Study.Phase!=EPhase::Playback)return;
    Study.Position=0;
    Study.Paused=false;
    DisplayWheelFrame(0);
}

void ACarPawn::StepReplayBack()
{
    if(Study.Phase!=EPhase::Playback)return;
    Study.Paused=true;
    DisplayWheelFrame(FMath::Max(0,Study.Frame-1));
    Study.Position=Study.Frames[Study.Frame].Time-Study.Frames[0].Time;
}

void ACarPawn::StepReplayForward()
{
    if(Study.Phase!=EPhase::Playback)return;
    Study.Paused=true;
    DisplayWheelFrame(FMath::Min(Study.Frames.Num()-1,Study.Frame+1));
    Study.Position=Study.Frames[Study.Frame].Time-Study.Frames[0].Time;
}

void ACarPawn::UpdateSetupStudy(float Delta)
{
    if(Study.Phase==EPhase::NextPass){BeginStudyPass();return;}
    if(Study.Phase==EPhase::Playback){
        if(Study.Paused)return;
        if(Study.Frame==Study.Frames.Num()-1){
            Study.Paused=true;
            if(Study.Film)FPlatformMisc::RequestExitWithStatus(false,0);
            return;
        }
        // Use the recorded sample nearest the playback clock. The plot, pose and
        // contact flag all refer to this exact post-physics sample.
        const double SampleTime=Study.Frames[0].Time+Study.Position;
        int32 Index=Study.Frame;
        while(Index+1<Study.Frames.Num() && .5*(Study.Frames[Index+1].Time+Study.Frames[Index].Time)<=SampleTime)++Index;
        DisplayWheelFrame(Index);
        if(Study.Film){
            const FString Name=FString::Printf(TEXT("frame-%05d.png"),Study.Screenshots++);
            FScreenshotRequest::RequestScreenshot(WheelFilmDirectory()/Name,false,false);
        }
        Study.Position+=Delta*.25;
        return;
    }
    if(Study.Phase!=EPhase::Running)return;
    if(bBenchRunning){
        if(Study.IsReplay())RecordWheelFrame();
        return;
    }
    bool Accepted=LastBenchResult.IsValid() && LastBenchResult->GetStringField(TEXT("run_id"))==Study.RunId
        && LastBenchResult->GetBoolField(TEXT("completed"));
    Study.Status=Accepted ? FString() : BenchStatus;
    if(Study.IsReplay() && Accepted){
        Accepted=Study.Frames.Num()>2 && Study.Frames[0].Hub.X<Study.BumpXcm[0] && Study.Frames.Last().Hub.X>Study.BumpXcm.Last();
        for(int32 I=1;Accepted && I<Study.Frames.Num();++I){
            const double Gap=Study.Frames[I].Time-Study.Frames[I-1].Time;
            Accepted=Gap>0 && Gap<.013 && !Study.Frames[I].Bones.IsEmpty();
        }
        if(!Accepted)Study.Status=TEXT("The recorded wheel pose or tire trace was incomplete.");
    }
    if(!Study.IsReplay() && Accepted){
        const auto M=LastBenchResult->GetObjectField(TEXT("metrics"));
        auto& R=Study.Results[Study.Pass];
        const auto& Loads=M->GetArrayField(TEXT("corner_load_mean_n"));
        R.Valid=Loads.Num()==4 && M->TryGetNumberField(TEXT("outside_front_compression_mean_cm"),R.OutsideCompressionCm);
        if(R.Valid){
            R.SpeedKmh=M->GetNumberField(TEXT("speed_mean_kmh"));
            R.InsideLoadN=Loads[1]->AsNumber();
            R.RollDeg=M->GetNumberField(TEXT("roll_excursion_mean_deg"));
            if(Study.Pass==0){++Study.Pass;Study.Phase=EPhase::NextPass;return;}
            if(FMath::Abs(R.SpeedKmh-Study.Results[0].SpeedKmh)>.2){
                Accepted=false;
                Study.Status=TEXT("Mean lap speeds differed by more than 0.20 km/h.");
            }
        }else{Accepted=false;Study.Status=TEXT("The measured lap had incomplete wheel data.");}
    }
    if(!Study.IsReplay())FrontSpringRate=Study.OriginalRate;
    OpenGarage();
    if(!Accepted){
        Study.Phase=EPhase::Failed;
        if(Study.Film)FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    if(!Study.IsReplay()){Study.Phase=EPhase::Results;return;}
    CreateReplayModel();
    Study.Phase=EPhase::Playback;
    if(Study.Film)IFileManager::Get().MakeDirectory(*WheelFilmDirectory(),true);
    DisplayWheelFrame(0);
}

void ACarPawn::EndSetupStudy()
{
    if(!Study.Active())return;
    CancelBench();
    if(!Study.IsReplay())FrontSpringRate=Study.OriginalRate;
    SetPresentationInput(false);
    if(ReplayHardware){ReplayHardware->DestroyComponent();ReplayHardware=nullptr;}
    if(ReplayShell){ReplayShell->DestroyComponent();ReplayShell=nullptr;}
    if(ReplayBody){
        DriverBody->AttachToComponent(GetMesh(),FAttachmentTransformRules::KeepRelativeTransform);
        ReplayBody->DestroyComponent();ReplayBody=nullptr;
    }
    Study={};
    OpenGarage();
}
