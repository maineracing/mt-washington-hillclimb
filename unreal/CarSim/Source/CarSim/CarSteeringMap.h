#pragma once
#include "ChaosWheeledVehicleMovementComponent.h"
#include "SteeringSystem.h"

// Evaluate a copy of the native Ackermann linkage on the game thread.
struct FCarSteeringMap {
    FVehicleSteeringConfig Source;
    Chaos::FSimpleSteeringSim Model;

    FCarSteeringMap(const FVehicleSteeringConfig& In, FVector2D Dimensions)
        : Source(In), Model(&Source.GetPhysicsSteeringConfig(Dimensions)) {}

    double CommandForMeanAngle(double Degrees, double ForwardMps, double MaxAngle) {
        const double Scale = Model.GetSteeringFromVelocity(ForwardMps*2.23693629);
        auto Angle = [&](double Command) {
            return .5*(Model.GetSteeringAngle(Command*Scale,MaxAngle,-1)
                      + Model.GetSteeringAngle(Command*Scale,MaxAngle,1));
        };
        double Low = -1, High = 1;
        if (Degrees <= Angle(Low)) return Low;
        if (Degrees >= Angle(High)) return High;
        for (int32 I = 0; I < 20; ++I) {
            const double Mid = (Low+High)/2;
            if (Angle(Mid) < Degrees) Low = Mid;
            else High = Mid;
        }
        return (Low+High)/2;
    }
};

TArray<FVector> CarWheelRestLayout(USkeletalMeshComponent* Mesh,
    const UChaosWheeledVehicleMovementComponent& Movement, FVector2D& Dimensions);
