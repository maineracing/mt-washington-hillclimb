#include "CarSteeringMap.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"

TArray<FVector> CarWheelRestLayout(USkeletalMeshComponent* Mesh,
    const UChaosWheeledVehicleMovementComponent& Movement, FVector2D& Dimensions)
{
    // Reconstruct the native steering linkage dimensions from the rest pose.
    FMatrix RootBody = FMatrix::Identity;
    const auto* Asset = Mesh->GetSkinnedAsset();
    if (const auto* Body = Mesh->GetBodyInstance(); Body && Body->BodySetup.IsValid())
        RootBody = Asset->GetComposedRefPoseMatrix(Body->BodySetup->BoneName);

    TArray<FVector> Rest;
    Dimensions = FVector2D::ZeroVector;
    for (const auto& Setup : Movement.WheelSetups) {
        FVector Offset = Setup.WheelClass.GetDefaultObject()->Offset + Setup.AdditionalOffset;
        if (Setup.BoneName != NAME_None) {
            const FVector Bone = Asset->GetComposedRefPoseMatrix(Setup.BoneName).GetOrigin();
            Offset += RootBody.InverseTransformPosition(Bone * Mesh->GetRelativeScale3D());
        }
        Rest.Add(Offset);
        Dimensions.X = FMath::Max(Dimensions.X, FMath::Abs(Offset.X)*2);
        Dimensions.Y = FMath::Max(Dimensions.Y, FMath::Abs(Offset.Y)*2);
    }
    return Rest;
}
