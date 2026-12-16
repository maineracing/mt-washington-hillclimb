#include "CarLab.h"
#include "MiniRallyRoad.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "ChaosWheeledVehicleMovementComponent.h"

namespace
{
// Probe the actual collision surface, independently of the visual mesh.
bool GroundPoint(ACarPawn& Car,FVector P,FVector& Result)
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ForestTest),true,&Car);
    if(!Car.GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,600),P-FVector(0,0,600),ECC_WorldDynamic,Params))return false;
    Result=Hit.ImpactPoint;
    return true;
}

bool PrepareImpact(ACarPawn& Car,FName Name,FJsonObject& Report,FVector& Target,float& Heading)
{
    const auto* Route=Car.CircuitRoute();
    TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Route->GetOwner());
    auto* Match=Groups.FindByPredicate([&](const auto* G){return G->GetFName()==Name;});
    if(!Match)return false;
    const auto* Group=*Match;
    const bool Tree=Name==TEXT("ForestTrunks");
    const FString Prefix=Tree ? TEXT("tree_") : TEXT("rock_");
    const int Count=Group->GetInstanceCount();
    Report.SetNumberField(Prefix+TEXT("count"),Count);
    double MinClear=1.e6;
    double MaxHeight=0;
    for(int I=0;I<Count;++I){
        FTransform T;
        if(!Group->GetInstanceTransform(I,T,true))return false;
        const FVector Center=T.GetLocation();
        const auto Road=Route->FindLocationClosestToWorldLocation(Center,ESplineCoordinateSpace::World);
        const FVector Scale=T.GetScale3D();
        MinClear=FMath::Min(MinClear,FVector::Dist2D(Center,Road)*.01-.5*Scale.Size2D());
        MaxHeight=FMath::Max(MaxHeight,Scale.Z);
    }
    Report.SetNumberField(Prefix+TEXT("clear_m"),MinClear);
    Report.SetNumberField(Prefix+TEXT("max_height_m"),MaxHeight);
    if(MinClear<8. || Count<10)return false;
    // Select an actual solid with an unobstructed, nearly level approach.
    // Test alongside it too so a large collision box cannot pass the test.
    for(int I=0;I<Count;++I){
        FTransform T;
        Group->GetInstanceTransform(I,T,true);
        const FVector Center=T.GetLocation(),Scale=T.GetScale3D();
        if(Scale.Z<(Tree ? 2. : .58))continue;
        const auto Road=Route->FindLocationClosestToWorldLocation(Center,ESplineCoordinateSpace::World);
        if(FVector::Dist2D(Road,Center)>2600.)continue;
        const FVector X=T.GetUnitAxis(EAxis::X),Y=T.GetUnitAxis(EAxis::Y);
        FVector Floor,Start;
        if(!GroundPoint(Car,Center,Floor) || !GroundPoint(Car,Center-650.*X,Start) ||
           FMath::Abs(Start.Z-Floor.Z)>25. || Center.Z+50.*Scale.Z<Floor.Z+45.)continue;
        FHitResult Hit;
        const FVector At=Floor+FVector(0,0,43);
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(ForestClear),false,&Car);
        const auto Box=FCollisionShape::MakeBox(FVector(2,76,18));
        if(!Car.GetWorld()->SweepSingleByChannel(Hit,At-860.*X,At,T.GetRotation(),ECC_Vehicle,Box,Params)
            || Hit.GetComponent()!=Group || Hit.Item!=I)continue;
        const FVector Beside=At+Y*(50.*Scale.Y+110.);
        if(Car.GetWorld()->SweepSingleByChannel(Hit,Beside-200.*X,Beside+200.*X,T.GetRotation(),ECC_Vehicle,Box,Params))continue;
        Report.SetBoolField(Prefix+TEXT("beside_clear"),true);
        Report.SetNumberField(Prefix+TEXT("target"),I);
        Target=Center;
        Heading=X.Rotation().Yaw;
        Car.ResetCar();
        Car.SetControls(0,0,0);
        Car.GetMesh()->SetAllBodiesNotifyRigidBodyCollision(true);
        Car.SetActorLocationAndRotation(Start+FVector(0,0,12),X.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
        Car.GetMesh()->SetPhysicsLinearVelocity(1800.*X);
        Car.GetMesh()->WakeAllRigidBodies();
        return true;
    }
    return false;
}
}

void ACarLabGameMode::RecordRallyHit(AActor*,AActor*,FVector Impulse,const FHitResult& Hit)
{
    // Chassis collision notifications are separate from the per-wheel ray forces.
    if(TestName==TEXT("suite_crest") && WorkflowReference && WorkflowReference->HasField(TEXT("coast_time_s"))){
        auto& Report=*WorkflowReference;
        const double Ns=Impulse.Size()*.01; // kg cm/s to N s
        if(Ns>0.){
            Report.SetNumberField(TEXT("chassis_hits"),1+Report.GetNumberField(TEXT("chassis_hits")));
            Report.SetNumberField(TEXT("sum_impulse_ns"),Ns+Report.GetNumberField(TEXT("sum_impulse_ns")));
            if(Ns>Report.GetNumberField(TEXT("peak_impulse_ns"))){
                Report.SetNumberField(TEXT("peak_impulse_ns"),Ns);
                Report.SetNumberField(TEXT("peak_after_coast_s"),GetWorld()->GetTimeSeconds()-Report.GetNumberField(TEXT("coast_time_s")));
            }
        }
        return;
    }
    if(WorkflowReference && Hit.GetComponent() && Hit.GetComponent()->GetFName()==ExpectedHillObstacle &&
       Impulse.SizeSquared()>0.)WorkflowReference->SetBoolField(TEXT("hit"),true);
}

void ACarLabGameMode::TickRallyGroundTest(ACarPawn* Car)
{
    auto Finish=[&](bool Passed){
        bWroteReport=true;
        WorkflowReference->SetNumberField(TEXT("phase"),WorkflowStage);
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    if(!WorkflowReference){
        WorkflowReference=MakeShared<FJsonObject>();
        Car->DriveRally();
        if(!Car->OnRally() || !Car->MiniRallyRoad){Finish(false);return;}
        Car->OnActorHit.AddDynamic(this,&ACarLabGameMode::RecordRallyHit);
        Car->SelectCircuitDriver(ECarCircuitDriver::Test);
        Elapsed=0;
    }
    auto& Report=*WorkflowReference;
    if(Elapsed>35.f || !Car->OnRally()){Finish(false);return;}
    if(WorkflowStage<=2 || WorkflowStage==7){
        const auto World=ESplineCoordinateSpace::World;
        auto* Path=Car->CircuitRoute();
        const FVector Center=Path->GetLocationAtDistanceAlongSpline(3000,World);
        const FVector Side=Path->GetRightVectorAtDistanceAlongSpline(3000,World);
        if(!WorkflowStage){
            FVector Left,Right,Crown;
            if(!GroundPoint(*Car,Center-80.*Side,Left)||!GroundPoint(*Car,Center+80.*Side,Right)||
               !GroundPoint(*Car,Center,Crown)){Finish(false);return;}
            Report.SetNumberField(TEXT("rut_cm"),Crown.Z-.5*(Left.Z+Right.Z));
            DriveStart=Right;
            Report.SetNumberField(TEXT("fresh_grip"),Car->MiniRallyRoad->Contact(DriveStart).Grip);
            ++WorkflowStage;
            return;
        }
        if(Car->TrackProgress<.075f || Car->TrackProgress>.5f)return;
        FVector P;
        if(!GroundPoint(*Car,DriveStart,P)){Finish(false);return;}
        if(WorkflowStage==7){
            auto& Road=*Car->MiniRallyRoad;
            const auto Fixed=Road.Contact(DriveStart);
            Report.SetNumberField(TEXT("fixed_error_mm"),FMath::Abs(DriveStart.Z-P.Z)*10.);
            Report.SetNumberField(TEXT("fixed_grip"),Fixed.Grip);
            if(Car->bRoadWear || FMath::Abs(DriveStart.Z-P.Z)>.01 || Fixed.WearMm!=0 ||
               Road.PrintAt(P)!=0 || Road.GravelAt(P)!=1 || Fixed.Grip!=Report.GetNumberField(TEXT("fresh_grip"))){
                Finish(false);return;
            }
            Car->SetRoadWear(true);
            if(!GroundPoint(*Car,DriveStart,P)){Finish(false);return;}
            Report.SetNumberField(TEXT("restored_mm"),(DriveStart.Z-P.Z)*10.);
            if(FMath::Abs((DriveStart.Z-P.Z)*10.-Report.GetNumberField(TEXT("pass_two_mm")))>.1 ||
               Road.GravelAt(P)!=Report.GetNumberField(TEXT("floor_2")) ||
               Road.PrintAt(P)!=Report.GetNumberField(TEXT("pass_two_print"))){Finish(false);return;}
        }else{
            const auto& Road=*Car->MiniRallyRoad;
            const bool First=WorkflowStage==1;
            const float Floor=Road.GravelAt(P);
            float Left=1.f,Right=1.f;
            for(int I=4;I<=10;++I){
                Left=FMath::Max(Left,Road.GravelAt(P-Side*(I*4.)));
                Right=FMath::Max(Right,Road.GravelAt(P+Side*(I*4.)));
            }
            Report.SetNumberField(First?TEXT("floor_1"):TEXT("floor_2"),Floor);
            Report.SetNumberField(First?TEXT("left_1"):TEXT("left_2"),Left);
            Report.SetNumberField(First?TEXT("right_1"):TEXT("right_2"),Right);
            if(Floor>=1 || Left<=1 || Right<=1 || (!First &&
               (Floor>=Report.GetNumberField(TEXT("floor_1")) || Left<=Report.GetNumberField(TEXT("left_1")) ||
                Right<=Report.GetNumberField(TEXT("right_1"))))){Finish(false);return;}
        }
        const auto Contact=Car->MiniRallyRoad->Contact(P);
        const double Wear=(DriveStart.Z-P.Z)*10.;
        const float Print=Car->MiniRallyRoad->PrintAt(DriveStart);
        Report.SetNumberField(WorkflowStage==1?TEXT("pass_one_print"):TEXT("pass_two_print"),Print);
        Report.SetNumberField(WorkflowStage==1?TEXT("pass_one_mm"):TEXT("pass_two_mm"),Wear);
        Report.SetNumberField(TEXT("published_mm"),Contact.WearMm);
        if(WorkflowStage!=7){
            if(WorkflowStage==2)Car->SetRoadWear(false);
            Car->ResetCar();
            WorkflowStage=WorkflowStage==1 ? 2 : 7;
            Elapsed=0;
            return;
        }
        Car->SelectCircuitDriver(ECarCircuitDriver::Human);
        Car->RecoverRally();
        if(!GroundPoint(*Car,DriveStart,P)){Finish(false);return;}
        Report.SetNumberField(TEXT("after_rejoin_mm"),(DriveStart.Z-P.Z)*10.);
        Report.SetNumberField(TEXT("rejoin_print"),Car->MiniRallyRoad->PrintAt(DriveStart));
        Report.SetNumberField(TEXT("untouched_print"),Car->MiniRallyRoad->PrintAt(DriveStart+210.*Side));
        Car->DriveRally();
        Report.SetNumberField(TEXT("reset_print"),Car->MiniRallyRoad->PrintAt(DriveStart));
        if(!GroundPoint(*Car,DriveStart,P)){Finish(false);return;}
        Report.SetNumberField(TEXT("reset_error_mm"),FMath::Abs(P.Z-DriveStart.Z)*10.);
        if(Car->MiniRallyRoad->GravelAt(P)!=1.f){Finish(false);return;}
        WorkflowStage=3;
    }
    if(WorkflowStage==3 || WorkflowStage==5){
        ExpectedHillObstacle=WorkflowStage==3 ? TEXT("ForestTrunks") : TEXT("ForestBoulders");
        Report.SetBoolField(TEXT("hit"),false);
        if(!PrepareImpact(*Car,ExpectedHillObstacle,Report,DriveStart,StartYaw)){Finish(false);return;}
        MaxSpeed=Elapsed=0;
        ++WorkflowStage;
        return;
    }
    const FVector Forward=FRotator(0,StartYaw,0).Vector();
    const FVector Velocity=Car->GetMesh()->GetPhysicsLinearVelocity()*.01;
    MaxSpeed=FMath::Max(MaxSpeed,float(FVector::DotProduct(Forward,Velocity)));
    if(Elapsed<.55f)return;
    const FString Prefix=WorkflowStage==4 ? TEXT("tree_") : TEXT("rock_");
    Report.SetBoolField(Prefix+TEXT("hit"),Report.GetBoolField(TEXT("hit")));
    Report.SetNumberField(Prefix+TEXT("entry_m_s"),MaxSpeed);
    Report.SetNumberField(Prefix+TEXT("exit_m_s"),Velocity.Size2D());
    const double Gap=FVector::DotProduct(DriveStart-Car->GetActorLocation(),Forward)*.01;
    Report.SetNumberField(Prefix+TEXT("gap_m"),Gap);
    if(!Report.GetBoolField(TEXT("hit")) || MaxSpeed<16 || Velocity.Size2D()>1.5 || Gap<1.){Finish(false);return;}
    if(WorkflowStage==4){++WorkflowStage;return;}
    const double First=Report.GetNumberField(TEXT("pass_one_mm")),Second=Report.GetNumberField(TEXT("pass_two_mm"));
    Finish(Report.GetNumberField(TEXT("rut_cm"))>1 && First>.5 && Second>First+.25 &&
        Report.GetNumberField(TEXT("pass_one_print"))>.1 &&
        Report.GetNumberField(TEXT("pass_two_print"))>Report.GetNumberField(TEXT("pass_one_print")) &&
        Report.GetNumberField(TEXT("rejoin_print"))==Report.GetNumberField(TEXT("pass_two_print")) &&
        Report.GetNumberField(TEXT("untouched_print"))==0 && Report.GetNumberField(TEXT("reset_print"))==0 &&
        FMath::Abs(Second-Report.GetNumberField(TEXT("published_mm")))<1. &&
        FMath::Abs(Second-Report.GetNumberField(TEXT("after_rejoin_mm")))<.1 &&
        Report.GetNumberField(TEXT("reset_error_mm"))<.1);
}
