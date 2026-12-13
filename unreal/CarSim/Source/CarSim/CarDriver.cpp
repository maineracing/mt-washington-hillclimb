#include "CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void ACarPawn::CreateDriver()
{
    auto Part = [this](FName Name, const TCHAR* Asset, USceneComponent* Parent) {
        auto* PartMesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        PartMesh->SetupAttachment(Parent);
        PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PartMesh->BodyInstance.bAutoWeld = false;
        PartMesh->SetGenerateOverlapEvents(false);
        PartMesh->SetCanEverAffectNavigation(false);
        PartMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Asset));
        return PartMesh;
    };
    DriverBody = Part(TEXT("DriverBody"),TEXT("/Game/VehicleLab/SM_MidnightDriver.SM_MidnightDriver"),GetMesh());
    SteeringWheel = Part(TEXT("SteeringWheel"),TEXT("/Game/VehicleLab/SM_MidnightSteering.SM_MidnightSteering"),DriverBody);
    for (int32 I=0; I<2; ++I) {
        UpperArm[I] = Part(I ? TEXT("UpperArmR") : TEXT("UpperArmL"),TEXT("/Game/VehicleLab/SM_MidnightSleeve.SM_MidnightSleeve"),DriverBody);
        Forearm[I] = Part(I ? TEXT("ForearmR") : TEXT("ForearmL"),TEXT("/Game/VehicleLab/SM_MidnightForearm.SM_MidnightForearm"),DriverBody);
    }
    PoseDriver(0.f);
}

float ACarPawn::RoadWheelAngle() const
{
    const auto& Wheels = Movement()->Wheels;
    return Wheels.Num()>=2 && Wheels[0] && Wheels[1]
        ? .5f*(Wheels[0]->GetSteerAngle()+Wheels[1]->GetSteerAngle()) : 0.f;
}

void ACarPawn::PoseDriver(float RoadAngle)
{
    // A quick rack with a limited crossed-arm reach. Gloves are part of the
    // rotating mesh. The two wrist anchors are in its local hub coordinates.
    const float Roll = FMath::Clamp(4.f*RoadAngle,-108.f,108.f);
    const FTransform Hub(FRotator(-13,0,Roll),FVector(23,-34,93));
    SteeringWheel->SetRelativeTransform(Hub);
    auto Sleeve = [](UStaticMeshComponent* PartMesh, const FVector& Start, const FVector& End) {
        const FVector Axis = End-Start;
        PartMesh->SetRelativeTransform(FTransform(Axis.Rotation(),Start,FVector(Axis.Size()/28.,1.,1.)));
    };
    for (int32 I=0; I<2; ++I) {
        const double Side = I ? 1. : -1.;
        const FVector Shoulder(-20,-34+Side*17.5,97);
        const FVector Wrist = Hub.TransformPosition(FVector(-6.8,Side*16,-2));
        const FVector Reach = Wrist-Shoulder;
        // Two equal 28 cm segments. Pick the elbow below the line of reach
        // and slightly outboard so it clears the torso on either lock.
        const FVector Bend = FVector::VectorPlaneProject(FVector(0,Side*.26,-1),Reach.GetSafeNormal()).GetSafeNormal();
        const double Height = FMath::Sqrt(FMath::Max(0.,28.*28.-.25*Reach.SizeSquared()));
        const FVector Elbow = Shoulder+.5*Reach+Height*Bend;
        Sleeve(UpperArm[I],Shoulder,Elbow);
        Sleeve(Forearm[I],Elbow,Wrist);
    }
}
