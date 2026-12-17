#pragma once

#include "ChaosWheeledVehicleMovementComponent.h"
#include "Midnight2026.h"
#include "CarDriverAids.h"
#include "CarTires.h"
#include "CarMovement.generated.h"

namespace Midnight2026
{
    // Grip is relative to the center material. Response is the lateral slope scale.
    CarTires::FContact SampleTread(UWorld& World, FHitResult& Center, const FVector& Start, const FVector& End,
        const FVector& Offset, const FCollisionQueryParams& Query, const FCollisionResponseParams& Channels,
        ECarTire TireType=ECarTire::Racing);
}

// A simulation can outlive its game-thread owner during a setup change.
// Publish both normalized readings together without accessing a pawn on the physics thread.
struct FCarPowerReading
{
    TSharedPtr<struct FCarPhysicsLog,ESPMode::ThreadSafe> PhysicsLog;
    TSharedPtr<struct FMiniRallyRoad,ESPMode::ThreadSafe> MiniRallyRoad;
    // The game thread supplies the local uphill heading relative to the car.
    TAtomic<float> HillAlignment{1.f};
    TAtomic<int32> RallyBrakeLevel{1};
    TAtomic<uint32> Packed{0};
    // Last completed tire solve. Available even with telemetry recording off.
    TAtomic<float> FrontUse{0.f};
    void Publish(float Spool, float Pedal)
    {
        const auto Encode=[](float Value) -> uint32 {
            if (!FMath::IsFinite(Value)) return 0;
            return uint32(FMath::RoundToInt(FMath::Clamp(Value,0.f,1.f)*10000.f));
        };
        Packed.Store((Encode(Spool)<<16) | Encode(Pedal));
    }
    FVector2f Read() const
    {
        const uint32 Value=Packed.Load();
        return FVector2f(float(Value>>16)*.0001f,float(Value&0xffff)*.0001f);
    }
};

UCLASS()
class CARSIM_API UCarMovement : public UChaosWheeledVehicleMovementComponent
{
    GENERATED_BODY()
public:
    enum class EContactModel { Legacy, Point, Rolling };
    static EContactModel ContactModel();
    static const TCHAR* ContactModelName();
    void WriteDamperConditions(class FJsonObject& Out) const;

    // Copied into the physics-thread simulation on creation.
    bool bMidnight2026 = false;
    TSharedPtr<struct FMiniRallyRoad,ESPMode::ThreadSafe> MiniRallyRoad;
    bool bRally = false;
    bool bWinter = false;
    EDirtBalance DirtBalance=EDirtBalance::Sport;
    int32 RallyBrakeLevel=1;
    void SetRallyBrakeLevel(int32 Level)
    {
        RallyBrakeLevel=FMath::Clamp(Level,0,2);
        if (PowerReading) PowerReading->RallyBrakeLevel.Store(RallyBrakeLevel);
    }
    FCarDriverAids DriverAids;
    ECarTire TireType=ECarTire::Racing;
    Midnight2026::FHandling Handling;
    TSharedPtr<FCarPowerReading,ESPMode::ThreadSafe> PowerReading;
protected:
    virtual TUniquePtr<Chaos::FSimpleWheeledVehicle> CreatePhysicsVehicle() override;
};
