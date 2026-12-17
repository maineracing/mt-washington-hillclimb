#include "CarLab.h"
#include "CarRoadSurface.h"
#include "CarDirtGround.h"
#include "CarSteeringMap.h"
#include "MiniRallyRoad.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
    // Metres, +X along the approach, +Y right. Keep the proving ground
    // clear of the production level. No changes to the cooked map.
    constexpr double DeckZ=300.;
    bool MakeDeck(ACarPawn* Car, int GravelSide, bool LooseExit,TArray<TWeakObjectPtr<AStaticMeshActor>>& Deck)
    {
        UWorld* World=Car->GetWorld();
        auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* Loose=LoadObject<UPhysicalMaterial>(nullptr,CarRoadSurface::GravelPath);
        if(!Cube || !Loose)return false;
        // Match the solver material_mu recorded on flat_circle_25m_1.
        auto* Paved=NewObject<UPhysicalMaterial>(Car);
        Paved->Friction=.70f;
        auto Strip=[&](double X0,double X1,double Y0,double Y1,UPhysicalMaterial* Material){
            auto* Block=World->SpawnActor<AStaticMeshActor>();
            if(!Block)return false;
            Deck.Add(Block);
            auto* Mesh=Block->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Cube);
            Block->SetActorScale3D(FVector(X1-X0,Y1-Y0,1));
            Block->SetActorLocation(FVector((X0+X1)*50,(Y0+Y1)*50,(DeckZ-.5)*100));
            Mesh->SetPhysMaterialOverride(Material);
            Mesh->SetCollisionResponseToAllChannels(ECR_Block);
            Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            return true;
        };
        if(LooseExit)return Strip(-140,240,-150,150,Loose);
        return Strip(-140,-5,-150,150,Paved)
            && Strip(-5,240,-150,0,GravelSide<0?Loose:Paved)
            && Strip(-5,240,0,150,GravelSide>0?Loose:Paved);
    }

    double Station(USplineComponent* Route,FVector PointCm)
    {
        return .01*Route->GetDistanceAlongSplineAtSplineInputKey(Route->FindInputKeyClosestToWorldLocation(PointCm));
    }
}

struct FCarDrivingRun
{
    TSharedRef<FJsonObject> Report=MakeShared<FJsonObject>();
    TSharedPtr<FCarSteeringMap> Linkage;
    int Sign=1,Pass=0,Frame=0,Entry=-1,Hz=120;
    float ApproachKmh=94;
    bool Control=false;
    double RearX=0,Base=0,Integral=0,Hold=0;
    TArray<TSharedPtr<FJsonValue>> Revisions;
    TArray<TWeakObjectPtr<AStaticMeshActor>> Deck;

    void Place(ACarPawn* Car,FVector P,FRotator Rotation)
    {
        Car->SetActorLocationAndRotation(P,Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Movement()->SetHandbrakeInput(false);
        Car->SetControls(0,0,0);
        Revisions.Add(MakeShared<FJsonValueNumber>(Car->SetupRevision));
        ++Pass;
        Frame=0;
        Integral=0;
    }

    void GravelPass(ACarPawn* Car)
    {
        if(Pass){
            Car->ResetCar();
            // Publish the final worn tiles while the car is off the line.
            // Keep the same road instance and its cuts across all three passes.
            if(!Control){
                Car->MiniRallyRoad->SetWear(false);
                Car->MiniRallyRoad->SetWear(true);
            }
        }
        auto* Route=Car->CircuitRoute();
        const double D=Sign>0?200:14200;
        FVector P=Route->GetLocationAtDistanceAlongSpline(D,ESplineCoordinateSpace::World);
        FVector Forward=Route->GetDirectionAtDistanceAlongSpline(D,ESplineCoordinateSpace::World)*Sign;
        Place(Car,P+FVector(0,0,15),Forward.Rotation());
    }

    double Pursue(ACarPawn* Car,FVector Rear,FVector Goal,double Dt)
    {
        const FVector Local=Car->GetActorTransform().InverseTransformVectorNoScale(Goal-Rear);
        const double Angle=FMath::RadiansToDegrees(FMath::Atan2(2*Base*Local.Y,FMath::Max(1.,Local.SizeSquared2D())));
        const double Command=Linkage->CommandForMeanAngle(Angle,Car->Movement()->GetForwardSpeed()/100,Car->MaxSteeringDeg);
        // Undo the signed square on the raw steering input, as on Mini Rally.
        return FMath::FInterpTo(double(Car->Steering),FMath::Sign(Command)*FMath::Sqrt(FMath::Abs(Command)),Dt,8.);
    }

    void Follow(ACarPawn* Car,double Speed,double TargetKmh,double Steer,double Dt)
    {
        const double Error=TargetKmh/3.6*FMath::Clamp((double(Frame)/Hz-1.)/5.,0.,1.)-Speed;
        Integral=FMath::Clamp(Integral+Error*Dt*.08,-.2,.4);
        Car->SetControls(FMath::Clamp(Error*.35+Integral+.035,0.,.7),FMath::Clamp(-Error*.4,0.,.5),Steer);
    }
};

void ACarLabGameMode::TickDrivingSuite(ACarPawn* Car,float Delta)
{
    const bool LooseExit=TestName==TEXT("suite_loose_exit");
    const bool Slalom=TestName==TEXT("suite_slalom"),Split=TestName==TEXT("suite_split");
    const bool Trail=TestName==TEXT("suite_trail"),Lift=TestName==TEXT("suite_lift"),Power=LooseExit || TestName==TEXT("suite_exit");
    const bool Gravel=TestName==TEXT("suite_gravel"),Crest=TestName==TEXT("suite_crest");
    if(!DrivingRun)DrivingRun=MakeShared<FCarDrivingRun>();
    auto& S=*DrivingRun;
    auto Finish=[&](bool Ok,const TCHAR* Reason){
        bWroteReport=true;
        if(Crest)Car->OnActorHit.RemoveDynamic(this,&ACarLabGameMode::RecordRallyHit);
        for(auto& Block:S.Deck)if(Block.IsValid())Block->Destroy();
        S.Deck.Reset();
        Car->SetControls(0,0,0);
        Car->RestoreExperimentClock();
        S.Report->SetStringField(TEXT("status"),Reason);
        S.Report->SetArrayField(TEXT("revisions"),S.Revisions);
        WriteLabTest(TestName,S.Report,Ok);
    };
    if(!S.Pass){
        FString Side;
        FParse::Value(FCommandLine::Get(),TEXT("SuiteSide="),Side);
        S.Sign=Side==TEXT("right")?1:-1;
        S.Control=FParse::Param(FCommandLine::Get(),TEXT("SuiteControl"));
        if((Side!=TEXT("right") && Side!=TEXT("left")) || !(Slalom||Split||Trail||Lift||Power||Gravel||Crest)
            || (S.Control && (Crest||Slalom)) || !FParse::Param(FCommandLine::Get(),TEXT("CarLogEveryFrame"))){
            Finish(false,TEXT("Invalid suite case, side, control or telemetry"));return;
        }
        S.Report->SetStringField(TEXT("protocol"),LooseExit ? TEXT("loose_exit_v1") : TEXT("driving_suite_v1"));
        S.Report->SetStringField(TEXT("side"),Side);
        S.Report->SetBoolField(TEXT("control"),S.Control);
        float OffsetCm=0;
        if(Crest){
            FParse::Value(FCommandLine::Get(),TEXT("SuiteCrestHz="),S.Hz);
            FParse::Value(FCommandLine::Get(),TEXT("SuiteOffsetCm="),OffsetCm);
            FParse::Value(FCommandLine::Get(),TEXT("SuiteApproachKmh="),S.ApproachKmh);
            if(!FMath::IsWithinInclusive(OffsetCm,-200.f,200.f)
                || !FMath::IsWithinInclusive(S.ApproachKmh,60.f,110.f)
                || !Car->ConfigureExperimentStepStudy(S.Hz)){
                Finish(false,TEXT("Invalid jump lane parameters"));return;
            }
            S.Report->SetNumberField(TEXT("hz"),S.Hz);
            S.Report->SetNumberField(TEXT("offset_cm"),OffsetCm);
            S.Report->SetNumberField(TEXT("target_kmh"),S.ApproachKmh);
        }
        Car->BeginExperimentClock();
        if(Gravel){
            Car->SetRoadWear(!S.Control);
            Car->DriveRally();
            if(!Car->OnRally() || !Car->MiniRallyRoad || !Car->CircuitRoute()){Finish(false,TEXT("Missing Mini Rally"));return;}
            S.GravelPass(Car);
        }else if(Crest){
            Car->DriveDirtPad();
            if(!Car->DirtSite){Finish(false,TEXT("Missing dirt pad"));return;}
            S.Place(Car,Car->DirtSite->GetActorLocation()+FVector(S.Sign>0?-6000:21900,DirtGround::JumpY*100+OffsetCm,15),
                FRotator(0,S.Sign>0?0:180,0));
            WorkflowReference=S.Report;
            S.Report->SetNumberField(TEXT("chassis_hits"),0);
            S.Report->SetNumberField(TEXT("peak_impulse_ns"),0);
            S.Report->SetNumberField(TEXT("sum_impulse_ns"),0);
            Car->GetMesh()->SetAllBodiesNotifyRigidBodyCollision(true);
            Car->OnActorHit.AddDynamic(this,&ACarLabGameMode::RecordRallyHit);
        }else{
            Car->bRacePadTest=true;
            Car->DrivePad();
            if(LooseExit) { Car->bDirtPad=true; Car->ResetCar(); }
            if(!MakeDeck(Car,Split && !S.Control?S.Sign:0,LooseExit,S.Deck)){Finish(false,TEXT("Missing test surface"));return;}
            S.Place(Car,FVector(-10000,0,DeckZ*100+15),FRotator::ZeroRotator);
        }
        auto* Move=Car->Movement();
        FVector2D Layout;
        const auto Wheels=CarWheelRestLayout(Car->GetMesh(),*Move,Layout);
        if(!Car->UsesRaceCar() || Wheels.Num()!=4 || Layout.Y<=0){Finish(false,TEXT("Race car setup unavailable"));return;}
        S.RearX=(Wheels[2].X+Wheels[3].X)/200;
        S.Base=(Wheels[0].X+Wheels[1].X)/200-S.RearX;
        S.Linkage=MakeShared<FCarSteeringMap>(Move->SteeringSetup,Layout);
        S.Report->SetNumberField(TEXT("peak_torque_nm"),Move->EngineSetup.MaxTorque);
        S.Report->SetNumberField(TEXT("rear_split"),Move->DifferentialSetup.FrontRearSplit);
        return;
    }

    const FVector P=Car->GetActorLocation()/100;
    const FVector Rear=P+Car->GetActorForwardVector()*S.RearX;
    const double Speed=Car->GetMesh()->GetPhysicsLinearVelocity().Size2D()/100;
    if(++S.Frame>30*S.Hz || P.ContainsNaN() || !FMath::IsFinite(Speed) || Car->GetActorUpVector().Z<.5
        || !FMath::IsNearlyEqual(Delta,1.f/S.Hz,1.e-6f)){
        Finish(false,TEXT("Timeout, invalid state or timing"));return;
    }
    if(Gravel){
        auto* Route=Car->CircuitRoute();
        if(!Route || !Car->MiniRallyRoad){Finish(false,TEXT("Missing Mini Rally"));return;}
        const double D=Station(Route,P*100);
        if((S.Sign>0 && D>=142) || (S.Sign<0 && D<=2)){
            if(S.Frame<5*120){Finish(false,TEXT("Unexpected route station"));return;}
            if(S.Pass==3)Finish(true,TEXT("Completed three passes"));
            else S.GravelPass(Car);
            return;
        }
        const double Aim=Station(Route,Rear*100)+S.Sign*6.;
        const FVector Goal=Route->GetLocationAtDistanceAlongSpline(Aim*100,ESplineCoordinateSpace::World)/100;
        S.Follow(Car,Speed,45,S.Pursue(Car,Rear,Goal,Delta),Delta);
        return;
    }
    if(Crest){
        if(!IsValid(Car->DirtSite)){Finish(false,TEXT("Missing dirt pad"));return;}
        const double X=P.X-Car->DirtSite->GetActorLocation().X/100;
        if(S.Sign>0?X>=210:X<=5){Finish(true,TEXT("Completed jump lane"));return;}
        if(S.Entry<0 && (S.Sign>0?X>=75:X<=141)){
            S.Entry=S.Frame;
            S.Report->SetNumberField(TEXT("coast_time_s"),GetWorld()->GetTimeSeconds());
            Car->MarkTelemetry();
        }
        if(S.Entry<0)S.Follow(Car,Speed,S.ApproachKmh,0,Delta);
        else Car->SetControls(0,0,0); // coast over the ramp and through recovery
        return;
    }
    if(P.Z<DeckZ-1 || FMath::Abs(P.Y)>140){Finish(false,TEXT("Left test surface"));return;}
    if(Slalom){
        if(P.X>=145){Finish(true,TEXT("Completed slalom"));return;}
        const double X=Rear.X+7;
        const double Envelope=FMath::SmoothStep(-8.,12.,X)*(1-FMath::SmoothStep(117.,137.,X));
        const double Y=S.Sign*1.8*Envelope*FMath::Cos(PI*(X-12)/21.);
        S.Follow(Car,Speed,55,S.Pursue(Car,Rear,FVector(X,Y,DeckZ),Delta),Delta);
        return;
    }
    if(S.Entry<0){
        if(P.X<0){S.Follow(Car,Speed,LooseExit?45:Split||Trail?80:60,0,Delta);return;}
        S.Entry=S.Frame;
        Car->MarkTelemetry();
    }
    const int N=S.Frame-S.Entry;
    const double T=N/120.;
    if(Split){
        Car->SetControls(0,1,0);
        if(Speed<.3)Finish(true,TEXT("Stopped"));
    }else if(Trail){
        const double Turn=FMath::Clamp((T-.2)/.8,0.,1.);
        const double Release=FMath::Clamp((T-1.7)/.7,0.,1.);
        Car->SetControls(0,S.Control?0:.42*(1-Turn),S.Sign*.48*Turn*(1-Release));
        if(N>=360)Finish(true,TEXT("Completed corner entry"));
    }else{
        const double Steer=S.Sign*(LooseExit?.48:.55)*FMath::Clamp(T/.65,0.,1.);
        if(N<240){
            S.Follow(Car,Speed,LooseExit?45:60,Steer,Delta);
            return;
        }
        if(N==240){
            S.Hold=Car->Throttle;
            S.Report->SetNumberField(TEXT("hold_pedal"),S.Hold);
            Car->MarkTelemetry();
        }
        const double Unwind=Power?FMath::Clamp(T-2.,0.,1.):0.;
        Car->SetControls(S.Control?S.Hold:Power?.85:0.,0,Steer*(1-Unwind));
        if(N>=384)Finish(true,TEXT("Completed pedal step"));
    }
}
