#include "CarHillClimb.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"

void ACarHillCourse::PrepareEdgePosts()
{
    for (const auto& Group : Roadside)
        if (Group && Group->GetFName()==TEXT("EdgePost")) EdgePosts=Group;

    // Older baked maps contain a single invisible triangle mesh for every
    // delineator. Leave all other static obstacle groups alone.
    for (AActor* Actor : GetLevel()->Actors)
        if (Actor && Actor->ActorHasTag(TEXT("HillEdgePostCollision")))
            Actor->SetActorEnableCollision(false);
}

void ACarHillCourse::RestoreEdgePosts()
{
    for (const auto& Pair : BrokenPosts) {
        if (auto* Piece=Pair.Value.Debris.Get()) Piece->Destroy();
        EdgePosts->UpdateInstanceTransform(Pair.Key,Pair.Value.Original,false,false,true);
    }
    if (!BrokenPosts.IsEmpty()) EdgePosts->MarkRenderStateDirty();
    BrokenPosts.Reset();
}

namespace
{
AActor* TossPost(ACarHillCourse& Course, UStaticMesh* Mesh, const FTransform& Post,
                 const FVector& Velocity, const FVector& FromCar)
{
    FActorSpawnParameters Spawn;
    Spawn.OverrideLevel=Course.GetLevel();
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Piece=Course.GetWorld()->SpawnActor<AActor>(Spawn);
    if (!Piece) return nullptr;

    // The baked post spans -32 to +96 cm. Only the exposed length breaks off.
    auto* Body=NewObject<UBoxComponent>(Piece);
    Piece->SetRootComponent(Body);
    Body->InitBoxExtent(FVector(5.5,7.2,48.));
    Body->SetWorldLocationAndRotation(Post.TransformPosition(FVector(0,0,49)),Post.GetRotation());
    Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Body->SetCollisionObjectType(ECC_PhysicsBody);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
    Body->SetGenerateOverlapEvents(false);
    Body->SetCanEverAffectNavigation(false);
    Body->BodyInstance.bUseCCD=true;
    Body->RegisterComponent();

    auto* Timber=NewObject<UStaticMeshComponent>(Piece);
    Timber->SetupAttachment(Body);
    Timber->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Timber->BodyInstance.bAutoWeld=false;
    Timber->SetStaticMesh(Mesh);
    Timber->SetRelativeScale3D(FVector(1,1,.75));
    Timber->SetRelativeLocation(FVector(0,0,-24));
    Timber->RegisterComponent();

    const double Speed=Velocity.Size2D();
    const FVector Direction=Velocity.GetSafeNormal2D();
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Direction);
    const double Glance=FMath::Clamp(FVector::DotProduct(Side,FromCar)/100.,-1.,1.);
    // A square strike pushes the timber ahead of the bumper. A glancing
    // strike deflects it out past the fender with less forward speed.
    const FVector Throw=(1.08-.45*FMath::Abs(Glance))*Direction+.62*Glance*Side;
    Body->SetSimulatePhysics(true);
    Body->SetPhysicsLinearVelocity(Throw*FMath::Min(Speed,3900.)+
        FVector::UpVector*FMath::Clamp(.17*Speed,48.,520.));
    Body->SetPhysicsAngularVelocityInRadians(FVector::CrossProduct(FVector::UpVector,Throw)*
        FMath::Clamp(Speed/165.,3.,19.) + FVector::UpVector*(Glance*4.));
    Piece->Tags.Add(TEXT("HillLoosePost"));
    Piece->SetLifeSpan(6.f);
    return Piece;
}
}

bool ACarHillCourse::StrikeEdgePosts(const FTransform& Car, const FVector& Travel, const FVector& Velocity)
{
    if (!EdgePosts) return false;
    // Query the existing instance tree, then sweep the bumper and flanks in
    // car space. Ignore discontinuities such as jumping to a practice gate.
    const FVector Step=Travel.SizeSquared()<FMath::Square(1200.) ? Travel : FVector::ZeroVector;
    const FBox Hull(FVector(-218,-101,-12),FVector(228,101,122));
    FBox Search=Hull.TransformBy(Car);
    Search+=Search.ShiftBy(-Step);
    bool Struck=false;
    for (int32 Index : EdgePosts->GetInstancesOverlappingBox(Search,true)) {
        FTransform Original;
        if (BrokenPosts.Contains(Index) || !EdgePosts->GetInstanceTransform(Index,Original,false) ||
            Original.GetScale3D().IsNearlyZero()) continue;
        const FTransform Post=Original*EdgePosts->GetComponentTransform();
        const FVector Center=Post.TransformPosition(FVector(0,0,50));
        const FVector End=Car.InverseTransformPosition(Center);
        const FVector Start=End+Car.InverseTransformVectorNoScale(Step);
        if (!Hull.IsInsideOrOn(End) && !FMath::LineBoxIntersection(Hull,Start,End,End-Start)) continue;

        // Scaling in place preserves all other instance indices and avoids
        // rebuilding the hierarchy when a single post goes down.
        FTransform Hidden=Original;
        Hidden.SetScale3D(FVector::ZeroVector);
        if (!EdgePosts->UpdateInstanceTransform(Index,Hidden,false,true,true)) continue;
        AActor* Piece=TossPost(*this,EdgePosts->GetStaticMesh(),Post,Velocity,Center-Car.GetLocation());
        BrokenPosts.Add(Index,FBrokenPost{Original,Piece});
        Struck=true;
    }
    return Struck;
}
