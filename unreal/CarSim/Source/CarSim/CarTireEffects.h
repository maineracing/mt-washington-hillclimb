#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "TireResponse.h"
#include "CarTireEffects.generated.h"

// One world-space batch for all three kinds of airborne material.
UCLASS()
class UCarTireEffects : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    UCarTireEffects();
    static uint8 LooseWheelMask(const class ACarPawn& Car);
    void Update(class ACarPawn& Car, float Delta, uint8 LooseWheels);
    void ResetEffects();
    int32 ActiveParticles() const { return Particles.Num(); }

private:
    enum class ETrace : uint8 { Rubber, Soil, Gravel, Snow };
    struct FTire
    {
        TireResponse::FResponse Response;
        FVector Anchor=FVector::ZeroVector;
        float Ink=0, StillTime=0, Puffs=0, Chips=0;
        ETrace Trace=ETrace::Rubber;
        bool Stamped=false;
    };
    struct FParticle
    {
        FVector Position, Velocity;
        FLinearColor Color;
        float Age, Life, Size, Angle;
        bool Chip;
    };
    FTire Tires[4];
    FRandomStream Random{6517};
    TArray<FParticle> Particles;
    TArray<FTransform> ParticleTransforms;
    TArray<float> ParticleData;
    UPROPERTY() TObjectPtr<UMaterialInterface> RubberMaterial;
    TArray<TWeakObjectPtr<class UDecalComponent>> Marks;
    int32 NextMark=0;

    void Deposit(FTire& Tire, const FVector& Point, const FVector& Forward, float Width,
        float Speed, float Ink, float Delta);
    void Spray(FTire& Tire, const FVector& Point, const FVector& Velocity, const FVector& Kick,
        const FVector& Outward, const TireResponse::FOutput& Output, float Delta, bool Water);
    void DrawParticles(float Delta);
};
