#include "CarTireEffects.h"
#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr int32 MaxMarks=384, MaxParticles=224;

    bool LooseSurface(const ACarPawn& Car, const FWheelStatus& Wheel)
    {
        if (Car.HillCourse) {
            static const FName Gravel(TEXT("PM_LooseGravel")), Soil(TEXT("PM_OffRoad"));
            const auto* Surface=Wheel.PhysMaterial.Get();
            return Surface && (Surface->GetFName()==Gravel || Surface->GetFName()==Soil);
        }
        // The facility's grass and road share the default physical material.
        // Query the surface at the patch without changing the lab's grip calibration.
        FHitResult Hit;
        const FVector Up(0,0,8);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TireSurface),false,&Car);
        if (!Car.GetWorld()->LineTraceSingleByChannel(Hit,Wheel.ContactPoint+Up,Wheel.ContactPoint-Up,
            ECC_WorldDynamic,Query) || !Hit.GetComponent()) return false;
        const auto* Surface=Hit.GetComponent()->GetMaterial(0);
        static const FName Grass(TEXT("M_Backdrop"));
        return Surface && Surface->GetFName()==Grass;
    }
}

UCarTireEffects::UCarTireEffects()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> SprayMaterial(TEXT("/Game/VehicleLab/Materials/M_TireSpray"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rubber(TEXT("/Game/VehicleLab/Materials/M_TireRubber"));
    RubberMaterial=Rubber.Object;
    SetStaticMesh(Plane.Object);
    SetMaterial(0,SprayMaterial.Object);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetAbsolute(true,true,true);
    NumCustomDataFloats=5; // RGB, opacity, grit mask
}

void UCarTireEffects::ResetEffects()
{
    for (auto& Tire:Tires) Tire={};
    for (auto& Mark:Marks)
        if (Mark.IsValid()) Mark->DestroyComponent();
    Marks.Reset();
    NextMark=0;
    Particles.Reset();
    SetVisibility(false);
    Random.Reset();
}

void UCarTireEffects::Deposit(FTire& Tire, const FVector& Point, const FVector& Forward,
    float Width, float Speed, float Ink, float Delta)
{
    const FVector Travel=Point-Tire.Anchor;
    const float Distance=Travel.Size();
    if (Tire.Ink==0 || Distance>FMath::Max(180.f,Speed*Delta*150.f+60.f)) {
        Tire.Anchor=Point;
        Tire.Ink=Ink;
        Tire.StillTime=0;
        Tire.Stamped=false;
        return;
    }

    // Short chords in tight arcs. A stationary burnout gets one footprint,
    // never a stack of decals at the same position.
    const bool Stationary=Distance<12.f;
    if (Stationary) {
        Tire.StillTime+=Delta;
        if (Tire.Stamped || Tire.StillTime<.14f || Ink==0) return;
    } else if (Ink>0 && Distance<FMath::Clamp(Speed*5.f,18.f,85.f)) {
        return;
    }
    const FVector Along=Stationary ? Forward : Travel/Distance;
    const FVector Center=Stationary ? Point : (Point+Tire.Anchor)*.5;
    const float Opacity=Stationary ? Ink : (Tire.Ink+Ink)*.5f;
    Tire.Anchor=Point;
    Tire.Ink=Ink;
    Tire.StillTime=0;
    Tire.Stamped=Stationary;

    // Project onto the actual pavement including its grade and painted lines.
    // UE decal U runs along local Z, V across Y, and X projects into the ground.
    if (Marks.Num()<=NextMark) Marks.AddDefaulted();
    UDecalComponent* Mark=Marks[NextMark].Get();
    if (!Mark) {
        Mark=NewObject<UDecalComponent>(GetOwner());
        Mark->SetDecalMaterial(RubberMaterial);
        Mark->FadeScreenSize=.002f;
        Mark->SetAbsolute(true,true,true);
        Marks[NextMark]=Mark;
    }
    NextMark=(NextMark+1)%MaxMarks;
    Mark->DecalSize=FVector(5.,Width*.52f,Stationary ? 11.f : Distance*.54f);
    Mark->SetWorldLocationAndRotation(Center,FRotationMatrix::MakeFromZX(Along,-FVector::UpVector).ToQuat());
    Mark->SetDecalColor(FLinearColor(.006f,.006f,.007f,Opacity));
    if (!Mark->IsRegistered()) Mark->RegisterComponent();
    Mark->SetFadeOut(35.f,15.f,false);
}

void UCarTireEffects::Spray(FTire& Tire, const FVector& Point, const FVector& Velocity, const FVector& Kick,
    const FVector& Outward, const TireResponse::FOutput& Output, float Delta)
{
    const bool Dirt=Output.Dirt>0;
    const float Amount=Dirt ? Output.Dirt : Output.Smoke;
    auto Range=[this](float A,float B) { return Random.FRandRange(A,B); };
    auto Emit=[&](float& Budget,float Rate,bool Chip) {
        Budget+=Rate*Delta;
        while (Budget>=1.f) {
            Budget-=1.f;
            if (Particles.Num()>=MaxParticles) continue;
            FParticle& P=Particles.AddDefaulted_GetRef();
            // Distribute births along this frame's travel, including at low frame rates.
            P.Position=Point-Velocity*(Budget/Rate)+Outward*Range(-9,9)+FVector(0,0,Chip ? 3 : 10);
            P.Velocity=Kick*Range(.65f,1.2f)+Outward*(Chip ? Range(-85,170) : Range(-27,95));
            const float Lift=Chip ? Range(145,315) : Range(60,115);
            P.Velocity.Z+=Lift;
            P.Age=0;
            P.Chip=Chip;
            P.Angle=Range(0,2*PI);
            P.Life=Chip ? 2.f*Lift/980.f : Dirt ? Range(.52f,.94f) : Range(.8f,1.35f);
            P.Size=Chip ? Range(2.1f,4.5f) : Range(55,82);
            P.Color=Chip ? FLinearColor(.062f,.036f,.018f,.98f) :
                Dirt ? FLinearColor(.38f,.257f,.145f,.15f) : FLinearColor(.61f,.64f,.66f,.062f);
            P.Color.A*=Range(.72f,1.f)*(Chip ? 1.f : FMath::Sqrt(Amount));
        }
    };
    const float PuffRate=FMath::Min(48.f,10.f+.024f*float(Velocity.Size2D()));
    Emit(Tire.Puffs,PuffRate*FMath::Sqrt(Amount),false);
    if (Dirt) Emit(Tire.Chips,34.f*Amount,true);
}

void UCarTireEffects::DrawParticles(float Delta)
{
    const auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || Particles.IsEmpty()) return;
    FVector Eye;
    FRotator View;
    PC->GetPlayerViewPoint(Eye,View);
    const FRotationMatrix Camera(View);
    const FQuat Facing=FRotationMatrix::MakeFromXY(Camera.GetUnitAxis(EAxis::Y),Camera.GetUnitAxis(EAxis::Z)).ToQuat();
    TArray<FTransform,TInlineAllocator<MaxParticles>> Transforms;
    TArray<float,TInlineAllocator<MaxParticles*5>> Data;
    for (int32 I=Particles.Num()-1; I>=0; --I) {
        FParticle& P=Particles[I];
        P.Age+=Delta;
        const float T=P.Age/P.Life;
        if (T>=1.f) {
            Particles.RemoveAtSwap(I,1,EAllowShrinking::No);
            continue;
        }
        if (P.Chip) {
            P.Position+=P.Velocity*Delta-FVector(0,0,490.f*Delta*Delta);
            P.Velocity.Z-=980.f*Delta;
        } else {
            P.Velocity*=FMath::Exp(-1.35f*Delta);
            P.Position+=P.Velocity*Delta;
        }
        const float Scale=.01f*P.Size*(P.Chip ? 1.f : 1.f+T*2.1f);
        const float Alpha=P.Color.A*(P.Chip ? 1.f-FMath::SmoothStep(.7f,1.f,T) :
            FMath::SmoothStep(0.f,.12f,T)*(1.f-FMath::SmoothStep(.13f,1.f,T)));
        const FQuat Rotation=Facing*FQuat(FVector::UpVector,P.Angle+T*(P.Chip ? 4.f : .55f));
        Transforms.Emplace(Rotation,P.Position,FVector(Scale,Scale*.83f,Scale));
        Data.Append({P.Color.R,P.Color.G,P.Color.B,Alpha,float(P.Chip)});
    }
    if (Transforms.IsEmpty()) {
        SetVisibility(false);
        return;
    }
    // Grow to the high water mark only. Collapse unused planes and upload once.
    while (GetInstanceCount()<Transforms.Num()) AddInstance(Transforms[GetInstanceCount()]);
    while (Transforms.Num()<GetInstanceCount()) {
        Transforms.Emplace(FQuat::Identity,Transforms[0].GetLocation(),FVector::ZeroVector);
        Data.AddZeroed(5);
    }
    SetCustomData(0,Transforms.Num()-1,Data);
    BatchUpdateInstancesTransforms(0,MakeArrayView(Transforms),false,true,true);
    SetVisibility(true);
}

void UCarTireEffects::Update(ACarPawn& Car, float Delta)
{
    if (Delta<=0) return;
    const auto* M=Car.Movement();
    for (int32 I=0; I<4; ++I) {
        FTire& Tire=Tires[I];
        if (!M->Wheels.IsValidIndex(I) || !M->Wheels[I] || Delta>.12f) {
            Tire={};
            continue;
        }
        const auto& W=M->GetWheelState(I);
        if (!W.bIsValid || !W.bInContact || W.SpringForce<=10000.f || W.ContactPoint.ContainsNaN()) {
            Tire={};
            continue;
        }
        const FVector Velocity=Car.GetMesh()->GetPhysicsLinearVelocityAtPoint(W.ContactPoint);
        const float Speed=Velocity.Size2D()*.01f;
        if (Speed<.4f && FMath::Abs(W.SlipMagnitude)<35.f) {
            Tire={};
            continue;
        }
        const auto* Wheel=M->Wheels[I].Get();
        const FQuat Heading=Car.GetActorQuat()*FRotator(0,Wheel->GetSteerAngle(),0).Quaternion();
        const FVector Forward=Heading.GetForwardVector();
        const float Along=FVector::DotProduct(Velocity,Forward);
        const bool Reverse=FMath::Abs(Along)<35.f ? M->GetCurrentGear()<0 : Along<0;
        const bool Loose=LooseSurface(Car,W);
        const TireResponse::FContact Contact{W.SpringForce*.01f,Speed,W.SlipMagnitude*(Reverse ? -.01f : .01f),
            FMath::Abs(W.SkidMagnitude)*.01f,FMath::Abs(FMath::RadiansToDegrees(W.SlipAngle)),
            FMath::Abs(W.DriveTorque)>20.f,W.BrakeTorque>20.f,Loose};
        const auto Output=Tire.Response.Update(Contact,Delta);
        const float Ink=Output.Rubber>.025f ? Output.Rubber : 0.f;
        if (Loose) Tire.Ink=0;
        else if (Ink>0 || Tire.Ink>0) {
            Deposit(Tire,W.ContactPoint,Forward,Wheel->WheelWidth,Speed,Ink,Delta);
            if (Ink==0) Tire.Ink=0;
        }
        if (Output.Dirt>0 || Output.Smoke>0) {
            // Eject loose material behind the rolling tread, including in reverse.
            const FVector Kick=Loose ? (-.13f*Velocity-.55f*Forward*W.SlipMagnitude).GetClampedToMaxSize(475.f)
                                      : -.45f*Forward*FMath::Clamp(W.SlipMagnitude,-200.f,300.f);
            const FVector Outward=(I%2 ? 1. : -1.)*Heading.GetRightVector();
            Spray(Tire,W.ContactPoint,Velocity,Kick,Outward,Output,Delta);
        }
    }
    DrawParticles(Delta);
}
