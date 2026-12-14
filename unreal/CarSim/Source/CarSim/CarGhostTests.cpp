#include "CarLab.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void ACarLabGameMode::TickGhostTest(ACarPawn* C)
{
    auto& G=C->Ghost;
    const bool Restart=TestName==TEXT("ghost_reload");
    auto Finish=[&](bool Pass,const FString& Status){
        auto R=MakeShared<FJsonObject>();
        R->SetStringField(TEXT("status"),Status);R->SetNumberField(TEXT("stage"),WorkflowStage);
        R->SetNumberField(TEXT("best_s"),G.Best.Duration());R->SetNumberField(TEXT("standing_s"),AIFirstLap);
        R->SetNumberField(TEXT("samples"),G.Best.Points.Num());R->SetNumberField(TEXT("delta_s"),G.Delta);
        R->SetNumberField(TEXT("last_50m_change_s"),G.Change50);R->SetStringField(TEXT("lap_state"),G.InvalidReason);
        bWroteReport=true;WriteLabTest(TestName,R,Pass);
    };
    if(Elapsed>180){Finish(false,TEXT("Timed out waiting for a clean comparison"));return;}
    if(WorkflowStage==0){
        // The first 100 m take 5 s, a stop lasts 2 s, then the next
        // 100 m take 10 s. Compare by distance while rendering by time.
        FGhostLap Reference;
        for(const FVector2f Pair:{FVector2f(0,0),FVector2f(10000,5),FVector2f(10000,7),FVector2f(20000,17)}){
            FGhostPoint Point;Point.Distance=Pair.X;Point.Time=Pair.Y;Point.Position.X=Pair.X;Reference.Points.Add(Point);
        }
        if(Reference.TimeAtDistance(15000)!=12 || Reference.TimeAtDistance(10000)!=5 ||
            Reference.AtTime(6).Position.X!=10000 || Reference.AtTime(10).Position.X!=13000){
            Finish(false,TEXT("Distance/time interpolation failed at a stop or speed change"));return;
        }
        C->OpenGarage();C->SelectCircuitDriver(ECarCircuitDriver::Limit);
        if(Restart && !G.Enabled){Finish(false,TEXT("Ghost visibility preference did not survive restart"));return;}
        if(!G.Enabled)C->ToggleLapGhost();
        WorkflowStage=1;return;
    }
    if(Restart){
        if(!G.HasPrevious)return;
        if(!G.Best.IsSet()){Finish(false,TEXT("No reference on fresh process"));return;}
        if(G.Visible && G.HasChange){Finish(!G.SaveFailed && G.HasDelta,TEXT("Replayed saved best after a process restart"));}return;
    }
    if(WorkflowStage==1){
        if(!G.Best.IsSet())return;
        AIFirstLap=G.Best.Duration();WorkflowStage=2;return;
    }
    if(WorkflowStage==2){
        bGhostSeen |= G.Visible && G.HasChange && G.Delta<-.1f;
        if(C->CompletedLaps<2 || G.Best.Duration()>=AIFirstLap-.1f)return;
        if(!bGhostSeen || G.SaveFailed){Finish(false,TEXT("Flying lap did not beat and save the first reference"));return;}
        // Double a real lap's time; the faster on-disk reference must survive.
        FGhostLap Slower=G.Best;
        for(auto& P:Slower.Points)P.Time*=2;
        const float Length=C->LabTrack->Route->GetSplineLength();
        if(!Slower.SaveBest(G.Directory,G.Course,uint8(C->CircuitDriver),Length) || Slower.Duration()!=G.Best.Duration()){
            Finish(false,TEXT("Slower lap replaced the best"));return;
        }
        // An interrupted or corrupt faster file cannot displace the valid reference.
        const FString Bad=G.Directory/TEXT("lap-0000000001.ghost");
        if(!FFileHelper::SaveStringToFile(TEXT("invalid"),*Bad)){Finish(false,TEXT("Could not stage corruption test"));return;}
        FGhostLap Recovered,WrongCourse;
        const bool Good=Recovered.LoadBest(G.Directory,G.Course,uint8(C->CircuitDriver),Length) && Recovered.Duration()==G.Best.Duration()
            && !WrongCourse.LoadBest(G.Directory,G.Course+1,uint8(C->CircuitDriver),Length);
        IFileManager::Get().Delete(*Bad);
        if(!Good){Finish(false,TEXT("Reference validation failed"));return;}
        // The 670 hp car ignores Lab engine torque. Use a slower tire setup
        // within the same profile to exercise a positive time delta.
        if(C->UsesRaceCar())C->TireGrip=.6f;
        else C->EngineTorqueNm=170;
        C->DriveTrack();C->SelectCircuitDriver(ECarCircuitDriver::Limit);
        WorkflowStage=3;return;
    }
    if(WorkflowStage==3){
        if(!G.Visible || !G.HasChange || G.Delta<.2f || G.Change50<.03f)return;
        TInlineComponentArray<UPrimitiveComponent*> Meshes(C);
        int32 Visuals=0;
        for(const auto* M:Meshes)if(M->GetName().StartsWith(TEXT("BestLap"))){
            if(M->GetCollisionEnabled()!=ECollisionEnabled::NoCollision || M->GetGenerateOverlapEvents()){Finish(false,TEXT("Ghost has physical collision"));return;}
            ++Visuals;
        }
        if(Visuals!=2){Finish(false,TEXT("Expected ghost body and wheels"));return;}
        C->ToggleLapGhost();
        if(G.Visible){Finish(false,TEXT("Toggle did not hide the ghost immediately"));return;}
        C->ToggleLapGhost();AITestMaxError=G.Best.Duration();
        C->SetActorLocation(C->GetActorLocation()+1100*C->GetActorRightVector(),false,nullptr,ETeleportType::TeleportPhysics);
        WorkflowStage=4;return;
    }
    if(WorkflowStage==4){
        if(G.Armed)return;
        if(G.Visible || G.HasDelta || G.Best.Duration()!=AITestMaxError){Finish(false,TEXT("Invalid lap changed the comparison"));return;}
        C->SelectCircuitDriver(ECarCircuitDriver::Human);WorkflowStage=5;return;
    }
    if(WorkflowStage==5){
        if(!G.HasPrevious)return;
        if(G.Best.IsSet() || G.Armed || G.HasDelta){Finish(false,TEXT("Driver handoff leaked AI reference"));return;}
        C->DriveTrack();C->SelectCircuitDriver(ECarCircuitDriver::Limit);WorkflowStage=6;return;
    }
    if(G.HasPrevious)Finish(G.Armed && !G.SaveFailed && G.Best.Duration()==AITestMaxError,TEXT("Clean laps, both delta signs, toggling, cut, reset and handoff verified"));
}
