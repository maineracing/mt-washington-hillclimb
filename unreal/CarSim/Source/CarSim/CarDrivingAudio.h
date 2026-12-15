#pragma once

#include "Components/SynthComponent.h"
#include "CarDrivingAudio.generated.h"

class UChaosWheeledVehicleMovementComponent;
struct FCarAudioControls;
struct FCarTireControls;
namespace TireAudio { struct FLevels; }

UCLASS()
class UCarAxleAudio : public USynthComponent
{
    GENERATED_BODY()
public:
    UCarAxleAudio(const FObjectInitializer& Initializer);
    void SetInputs(const TireAudio::FLevels& Levels, float Gain, const FVector& ListenerPosition,
        const FVector& ListenerFront, const FVector& ListenerRight);
    void SetFrontAxle(bool bFront) { bFrontAxle = bFront; }
protected:
    virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;
private:
    bool bFrontAxle = false;
    TSharedPtr<FCarTireControls, ESPMode::ThreadSafe> Controls;
};

UCLASS()
class UCarDrivingAudio : public USynthComponent
{
    GENERATED_BODY()

public:
    UCarDrivingAudio(const FObjectInitializer& Initializer);
    void StartVehicleAudio(const UChaosWheeledVehicleMovementComponent& Movement);
    void UpdateVehicle(UChaosWheeledVehicleMovementComponent& Movement, bool bGarage, float Delta, float EngineGain, float TireGain, uint8 LooseWheels);
    void ChassisImpact(float VelocityChangeCmS);
    void ResetContacts();

protected:
    virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
    TSharedPtr<FCarAudioControls, ESPMode::ThreadSafe> Controls;
    UPROPERTY(Transient) TObjectPtr<UCarAxleAudio> Axles[2];
    float PreviousLength[4] = {1, 1, 1, 1};
    float ImpactCooldown = 0;
    float PendingImpact = 0;
};
