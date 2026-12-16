#include "CarLab.h"
#include "CornerRoad.h"
#include "Misc/CommandLine.h"
#include "CarVenues.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

namespace
{
constexpr float SampleInterval=.05f;

uint32 CircuitSignature(USplineComponent& Route, const FCarRoute& Spec)
{
    // Hash the track the car actually drives, including the start line and direction.
    uint32 Signature=FCrc::StrCrc32(TEXT("Midnight handling circuit / centre within 6m / v1"));
    // The forest loop now has a different running surface and solid obstacles.
    // Leave the original paved signature and existing ghost files intact.
    if (Spec.Source==ECarRouteSource::Rally)
        Signature=FCrc::StrCrc32(TEXT("Forest / worn road v2"),Signature);
    if (Spec.TimingHalfWidthM!=6.f)
        Signature=FCrc::MemCrc32(&Spec.TimingHalfWidthM,sizeof(float),Signature);
    if (Spec.Source==ECarRouteSource::Rally && (Spec.SoilStartPct!=34 || Spec.SoilEndPct!=60)) {
        Signature=FCrc::MemCrc32(&Spec.SoilStartPct,sizeof(int32),Signature);
        Signature=FCrc::MemCrc32(&Spec.SoilEndPct,sizeof(int32),Signature);
    }
    const float Length=Route.GetSplineLength();
    for(float D=0;D<Length;D+=250.f){
        const FVector P=Route.GetLocationAtDistanceAlongSpline(D,ESplineCoordinateSpace::World);
        const int32 Mm[]={FMath::RoundToInt(P.X*10),FMath::RoundToInt(P.Y*10),FMath::RoundToInt(P.Z*10)};
        Signature=FCrc::MemCrc32(Mm,sizeof(Mm),Signature);
    }
    return Signature;
}

void SetGhostMeshFlags(UPrimitiveComponent* Mesh)
{
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    Mesh->BodyInstance.bAutoWeld=false;
}

const TCHAR* DriverFolder(ECarCircuitDriver Driver)
{
    if(Driver==ECarCircuitDriver::Limit)return TEXT("limit-ai");
    if(Driver==ECarCircuitDriver::Test)return TEXT("test-ai");
    return TEXT("human");
}
}

void ACarPawn::ToggleLapGhost()
{
    if(!bOnCircuit || bSetupOpen || Tour.Active || SpringComparison.Active || Study.Active())return;
    Ghost.Enabled=!Ghost.Enabled;
    GConfig->SetBool(TEXT("VehicleLab.Circuit"),TEXT("ShowBestLapGhost"),Ghost.Enabled,GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
    if(!Ghost.Enabled)HideGhostPose();
}

void ACarPawn::HideGhostPose()
{
    if(GhostShell && Ghost.Visible)GhostShell->SetVisibility(false,true);
    Ghost.Visible=false;
}

void ACarPawn::ResetGhostAttempt(bool AllowGridStart)
{
    HideGhostPose();
    Ghost.Armed=Ghost.HasPrevious=Ghost.HasDelta=Ghost.HasChange=false;
    Ghost.GridStart=AllowGridStart;
    Ghost.Current.Points.Reset();
    Ghost.Clock=Ghost.Furthest=0;
    Ghost.InvalidReason.Reset();
}

void ACarPawn::UpdateGhostLap(float Delta,float Distance,float Length,const FVector& Centerline)
{
    auto& G=Ghost;
    const auto& Spec=FCarVenueRegistry::Get().Base(OnRally()?ECarRouteSource::Rally:ECarRouteSource::Circuit);
    if(G.Course==0)G.Course=CircuitSignature(*CircuitRoute(),Spec);
    if(!G.HasPrevious){
        // Keep existing Lab laps in place and compare like cars after a profile switch.
        FString Directory=FPaths::ProjectSavedDir()/TEXT("Ghosts")/FString::Printf(TEXT("%08x"),G.Course);
        if(OnRally() && CornerRoad::Enabled())Directory/=(FParse::Param(FCommandLine::Get(),TEXT("GravelRide"))?(FParse::Param(FCommandLine::Get(),TEXT("RallyBalance"))?TEXT("RallyBalance1"):TEXT("GravelRide1")):TEXT("CornerMix1"));
        if(UsesRaceCar())Directory/=TEXT("midnight26");
        if(UsesRaceCar())Directory/=RoadCars::Key(RoadCar);
        Directory/=DriverFolder(CircuitDriver);
        if(G.Directory!=Directory){
            G.Directory=Directory;G.SaveFailed=false;
            G.Best.LoadBest(Directory,G.Course,uint8(CircuitDriver),Length);
        }
    }
    const FTransform Pose=GetMesh()->GetComponentTransform();
    const bool OnRoad=CrossTrackErrorM<=Spec.TimingHalfWidthM && FMath::Abs(Pose.GetLocation().Z-Centerline.Z)<300;
    // At rest on the grid, tiny chassis motion can project to either end of the closed spline.
    if((G.GridStart || (G.Armed && G.Furthest<75)) && Distance>Length-75 && GetVelocity().Size2D()<300)Distance=0;
    if(Distance>=Length)Distance=0;
    FGhostPoint Here{Distance,0,FVector3f(Pose.GetLocation()),FQuat4f(Pose.GetRotation())};
    if(!G.HasPrevious){
        G.Armed=G.GridStart && OnRoad && Distance<150;
        G.GridStart=false;
        if(G.Armed){FGhostPoint Start=Here;Start.Distance=0;G.Current.Points.Add(Start);}
        G.HasPrevious=true;G.Previous=Here;G.PreviousOnRoad=OnRoad;
        return;
    }
    const double PreviousTime=G.Clock;
    G.Clock+=Delta;
    const float RawStep=Distance-G.Previous.Distance;
    const bool ForwardWrap=RawStep<-Length*.5f;
    const bool BackwardWrap=RawStep>Length*.5f;
    const float Step=ForwardWrap?RawStep+Length:BackwardWrap?RawStep-Length:RawStep;
    const bool Continuous=Delta>0 && Delta<=.5f && FMath::Abs(Step)<=Delta*12000+75
        && FVector3f::Distance(Here.Position,G.Previous.Position)<=Delta*12000+75;
    const bool Cross=ForwardWrap && Step>0 && Continuous && OnRoad && G.PreviousOnRoad;
    if(G.Armed && (!OnRoad || !Continuous || BackwardWrap || (!ForwardWrap && Distance<G.Furthest-125) || G.Clock>1200)){
        G.Armed=false;G.Current.Points.Reset();
        G.InvalidReason=!OnRoad?TEXT("Lap invalid / off track"):TEXT("Lap invalid / restart at line");
    }
    if(Cross){
        const float Alpha=FMath::Clamp((Length-G.Previous.Distance)/Step,0.f,1.f);
        FGhostPoint Line=FGhostPoint::Blend(G.Previous,Here,Alpha);
        Line.Distance=Length;Line.Time=PreviousTime+Delta*Alpha;
        if(G.Armed && Line.Time>=Length/12000 && (!G.Best.IsSet() || Line.Time<G.Best.Duration())){
            if(Line.Time>G.Current.Points.Last().Time)G.Current.Points.Add(Line);
            else G.Current.Points.Last()=Line;
            G.Best=MoveTemp(G.Current);
            G.SaveFailed=!G.Best.SaveBest(G.Directory,G.Course,uint8(CircuitDriver),Length);
        }else if(G.Armed && G.SaveFailed){
            G.SaveFailed=!G.Best.SaveBest(G.Directory,G.Course,uint8(CircuitDriver),Length);
        }
        G.Current.Points.Reset();
        Line.Time=Line.Distance=0;
        G.Current.Points.Add(Line);
        G.Clock=Delta*(1.-Alpha);G.Furthest=0;
        G.Armed=true;G.InvalidReason.Reset();
    }
    G.HasDelta=G.Armed && G.Best.IsSet();
    G.HasChange=false;
    if(G.Armed){
        G.Furthest=FMath::Max(G.Furthest,Distance);
        Here.Distance=G.Furthest;Here.Time=G.Clock;
        if(Here.Time-G.Current.Points.Last().Time>=SampleInterval-1.e-5f)G.Current.Points.Add(Here);
        if(G.HasDelta){
            G.Delta=G.Clock-G.Best.TimeAtDistance(Distance);
            const float Earlier=Distance-5000;
            if(Earlier>=0 && Earlier<=G.Current.Points.Last().Distance){
                G.Change50=G.Delta-(G.Current.TimeAtDistance(Earlier)-G.Best.TimeAtDistance(Earlier));
                G.HasChange=true;
            }
        }
    }
    Here.Distance=Distance;
    G.Previous=Here;G.PreviousOnRoad=OnRoad;
    if(G.Enabled && G.HasDelta && G.Clock<=G.Best.Duration())ShowGhostPose();
    else HideGhostPose();
}

void ACarPawn::ShowGhostPose()
{
    const auto Point=Ghost.Best.AtTime(Ghost.Clock);
    const FVector Position(Point.Position);
    const float Fade=FMath::Clamp((FVector::Dist(GetActorLocation(),Position)-210)/310.,0.,1.);
    if(Fade<=.01f){HideGhostPose();return;}
    if(!GhostShell){
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/Materials/M_BestLapGhost.M_BestLapGhost"));
        if(!Material)return;
        GhostMaterial=UMaterialInstanceDynamic::Create(Material,this);
        GhostShell=NewObject<UStaticMeshComponent>(this,TEXT("BestLapBody"));
        SetGhostMeshFlags(GhostShell);
        GhostShell->SetStaticMesh(Exterior->GetStaticMesh());
        for(int32 I=0;I<GhostShell->GetNumMaterials();++I)GhostShell->SetMaterial(I,GhostMaterial);
        GhostShell->RegisterComponent();
        GhostWheels=NewObject<USkeletalMeshComponent>(this,TEXT("BestLapWheels"));
        SetGhostMeshFlags(GhostWheels);
        GhostWheels->SetupAttachment(GhostShell);
        GhostWheels->SetSkeletalMesh(GetMesh()->GetSkeletalMeshAsset());
        GhostWheels->RegisterComponent();
        const int32 Tire=GhostWheels->GetMaterialIndex(TEXT("Rubber_Tire"));
        const int32 Rim=GhostWheels->GetMaterialIndex(TEXT("Midnight_OZ_Graphite"));
        for(int32 I=0;I<GhostWheels->GetNumMaterials();++I){
            GhostWheels->SetMaterial(I,GhostMaterial);
            if(I!=Tire && I!=Rim)
                for(int32 L=0;L<GhostWheels->GetNumLODs();++L)GhostWheels->ShowMaterialSection(I,INDEX_NONE,false,L);
        }
    }
    GhostMaterial->SetScalarParameterValue(TEXT("Visibility"),Fade);
    GhostShell->SetWorldLocationAndRotation(Position,FQuat(Point.Rotation));
    if(!Ghost.Visible)GhostShell->SetVisibility(true,true);
    Ghost.Visible=true;
}
