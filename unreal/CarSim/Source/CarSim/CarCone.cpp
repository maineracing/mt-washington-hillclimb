#include "CarCone.h"
#include "CarLab.h"
#include "CarVenues.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectIterator.h"

void UCarCone::Place(AActor* Site,const FVector& Foot,FColor Color)
{
    auto* Cone=NewObject<UCarCone>(Site);
    Cone->Home=Foot+FVector(0,0,1);
    Cone->SetWorldLocation(Cone->Home);
    Cone->SetMobility(EComponentMobility::Movable);
    Cone->SetCanEverAffectNavigation(false);
    Cone->SetGenerateOverlapEvents(false);
    Cone->SetCollisionObjectType(ECC_PhysicsBody);
    Cone->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Cone->SetCollisionResponseToAllChannels(ECR_Block);
    Cone->BodyInstance.bUseCCD=true;
    Cone->BodyInstance.bAutoWeld=false;
    Cone->bUseComplexAsSimpleCollision=false;
    Cone->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color")));
    TArray<FVector> Points,Normals,Base,Shell;
    TArray<FColor> Paint;
    TArray<int32> Tri;
    auto Face=[&](FVector A,FVector B,FVector C,FVector D,FColor Shade) {
        const int I=Points.Num();
        Points.Append({A,B,C,D});
        const FVector N=FVector::CrossProduct(C-A,B-A).GetSafeNormal();
        for(int J=0;J<4;++J){ Paint.Add(Shade); Normals.Add(N); }
        Tri.Append({I,I+1,I+2,I,I+2,I+3});
    };
    const FColor Black(23,26,29);
    for(double Z:{0.,7.}) Base.Append({FVector(-24,-24,Z),FVector(24,-24,Z),FVector(24,24,Z),FVector(-24,24,Z)});
    Face(Base[0],Base[1],Base[2],Base[3],Black);
    Face(Base[7],Base[6],Base[5],Base[4],Black);
    for(int I=0;I<4;++I) Face(Base[I],Base[I+4],Base[(I+1)%4+4],Base[(I+1)%4],Black);
    const double Levels[]={7.,29.,39.,59.,68.,78.};
    auto Point=[](int I,double Z){
        const double A=I*PI/6.,R=22.-.22*Z;
        return FVector(R*FMath::Cos(A),R*FMath::Sin(A),Z);
    };
    for(int I=0;I<12;++I) {
        Shell.Add(Point(I,7));
        Shell.Add(Point(I,78));
        for(int K=0;K<5;++K) Face(Point(I,Levels[K]),Point(I,Levels[K+1]),Point(I+1,Levels[K+1]),
            Point(I+1,Levels[K]),K%2?FColor(246,238,208):Color);
    }
    Cone->CreateMeshSection(0,Points,Tri,Normals,{},Paint,{},false);
    Cone->SetCollisionConvexMeshes({Base,Shell});
    Cone->RegisterComponent();
    Cone->SetMassOverrideInKg(NAME_None,3.4f,true);
    Cone->SetCenterOfMass(FVector(0,0,-10));
    Cone->SetLinearDamping(.32f);
    Cone->SetAngularDamping(.85f);
    Cone->SetSimulatePhysics(true);
}

void UCarCone::PrepareFacility(UWorld* World)
{
    const FColor Orange(255,66,8);
    for(TActorIterator<AStaticMeshActor> It(World);It;++It) {
        auto* Original=It->GetStaticMeshComponent();
        if(!Original || !Original->GetStaticMesh() || Original->GetStaticMesh()->GetPathName()!=TEXT("/Engine/BasicShapes/Cone.Cone"))continue;
        if(!Original->GetMaterial(0) || Original->GetMaterial(0)->GetFName()!=TEXT("M_SafetyOrange"))continue;
        Original->SetVisibility(false);
        Original->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const FBox Bounds=Original->Bounds.GetBox();
        const FVector P=Bounds.GetCenter();
        Place(*It,FVector(P.X,P.Y,Bounds.Min.Z),Orange);
    }
    for(TActorIterator<ACarLabTrack> It(World);It;++It) {
        if(!It->Route) continue;
        const auto& Route=FCarVenueRegistry::Get().Base(ECarRouteSource::Circuit);
        CarSharedAssets::Place(*It,Route.Objects,It->Route->GetSplineLength()*.01,[&](double Station,double Offset) {
            const auto Local=ESplineCoordinateSpace::Local;
            const float D=float(Station*100.);
            const FVector Base=It->Route->GetLocationAtDistanceAlongSpline(D,Local)
                +Offset*100.*It->Route->GetRightVectorAtDistanceAlongSpline(D,Local);
            return FTransform(It->Route->GetDirectionAtDistanceAlongSpline(D,Local).Rotation(),Base);
        });
        for(float U:{.12f,.16f,.32f,.48f,.62f,.79f,.87f}) {
            const float D=U*It->Route->GetSplineLength();
            const auto Coord=ESplineCoordinateSpace::World;
            const FVector Center=It->Route->GetLocationAtDistanceAlongSpline(D,Coord);
            const FVector Right=It->Route->GetRightVectorAtDistanceAlongSpline(D,Coord);
            for(int Side:{-1,1}) {
                const FVector P=Center+Side*545.*Right;
                FHitResult Hit;
                if(World->LineTraceSingleByChannel(Hit,P+FVector(0,0,85),P-FVector(0,0,100),ECC_WorldDynamic)
                    && Hit.ImpactNormal.Z>.92) Place(*It,Hit.ImpactPoint,Orange);
            }
        }
    }
}

void UCarCone::ResetCourse(UWorld* World)
{
    for(TObjectIterator<UCarCone> It;It;++It) {
        if(It->GetWorld()!=World || !It->IsRegistered()) continue;
        It->SetPhysicsLinearVelocity(FVector::ZeroVector);
        It->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        It->SetWorldLocationAndRotation(It->Home,FQuat::Identity,false,nullptr,ETeleportType::TeleportPhysics);
        It->WakeAllRigidBodies();
    }
}
