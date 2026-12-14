#include "CarLab.h"
#include "CarMovement.h"
#include "CarSteeringMap.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace {
float SignedAngle(const FVector& From, const FVector& To)
{
    return FMath::Atan2(From.X * To.Y - From.Y * To.X, From.X * To.X + From.Y * To.Y);
}
}

const TCHAR* FLimitDriverState::StatusText(float Brake) const
{
    switch (Response) {
        case ELimitResponse::FrontSlip: return TEXT("Easing off / front push");
        case ELimitResponse::RearSlip: return TEXT("Easing off / rear slide");
        case ELimitResponse::Wheelspin: return TEXT("Easing off / wheelspin");
        case ELimitResponse::ContactLoss: return TEXT("Easing off / contact loss");
        case ELimitResponse::Rejoin: return TEXT("Recovering the line");
        default: return Brake > .05f ? TEXT("Braking") : TEXT("Pushing");
    }
}

void ACarPawn::UpdateLimitDriver(float Delta, float Distance, const FVector& Nearest)
{
    auto& Driver = LimitDriver;
    const auto* Route = CircuitRoute();
    const float Length = Route->GetSplineLength();
    const float Speed = GetVelocity().Size2D() * .01f;
    // Cache signed curvature at approximately five-metre intervals. Sample both
    // sides of each station so the approach to the start line wraps smoothly.
    if (Driver.CurvaturePerM.IsEmpty()) {
        FVector2D Dimensions;
        const auto Rest = CarWheelRestLayout(GetMesh(),*Movement(),Dimensions);
        if (Rest.Num()==4 && Dimensions.X>0 && Dimensions.Y>0) {
            Driver.WheelbaseM = (Rest[0].X+Rest[1].X-Rest[2].X-Rest[3].X)/200.f;
            Driver.SteeringMap = MakeShared<FCarSteeringMap>(Movement()->SteeringSetup,Dimensions);
        }
        const int32 Count = FMath::Max(3, FMath::CeilToInt(Length / 500.f));
        Driver.CurvaturePerM.Reserve(Count);
        for (int32 I = 0; I < Count; ++I) {
            const float At = Length * I / Count;
            auto Tangent = [&](float Offset) {
                return Route->GetDirectionAtDistanceAlongSpline(FMath::Fmod(At+Offset+Length,Length),ESplineCoordinateSpace::World);
            };
            Driver.CurvaturePerM.Add(SignedAngle(Tangent(-400),Tangent(400)) / 8.f);
        }
    }
    auto Curvature = [&](float AheadM) {
        const int32 Count = Driver.CurvaturePerM.Num();
        const float Index = FMath::Fmod(Distance+100.f*AheadM,Length) * Count / Length;
        const int32 I = FMath::FloorToInt(Index);
        return FMath::Lerp(Driver.CurvaturePerM[I % Count],Driver.CurvaturePerM[(I+1) % Count],Index-I);
    };

    auto* M = Movement();
    float SlipDeg[2] = {}, GripSum = 0, Wheelspin = 0;
    int32 Contacts = 0;
    for (int32 I = 0; I < FMath::Min(4,M->Wheels.Num()); ++I) {
        const auto& W = M->GetWheelState(I);
        if (!W.bIsValid || !W.bInContact) continue;
        ++Contacts;
        GripSum += W.PhysMaterial.IsValid() ? W.PhysMaterial->Friction *
            CarTires::Contact(TireType,W.PhysMaterial->GetFName()).Grip : .7f;
        SlipDeg[I/2] = FMath::Max(SlipDeg[I/2], FMath::Abs(FMath::RadiansToDegrees(W.SlipAngle)));
        if (W.bIsSlipping) Wheelspin = FMath::Max(Wheelspin, W.SlipMagnitude * .01f);
    }
    Driver.FrontSlipDeg = FMath::FInterpTo(Driver.FrontSlipDeg, SlipDeg[0], Delta, 8.f);
    Driver.RearSlipDeg = FMath::FInterpTo(Driver.RearSlipDeg, SlipDeg[1], Delta, 8.f);
    // Plan against the front axle at static load. Leave the extra rear grip
    // and speed-dependent downforce in reserve for line corrections.
    const bool Race=UsesRaceCar();
    // ApplySetup configures the wheel archetype used to build the Chaos sim.
    const float Grip = Race ? GetDefault<UCarFrontWheel>()->FrictionForceMultiplier *
        CastChecked<UCarMovement>(M)->Handling.GripScale : TireGrip;
    const float GripAccel = FMath::Clamp((Contacts ? GripSum / Contacts : .7f) * Grip * 9.81f, 1.f, 16.f);
    const float Bend = Curvature(2.f + Speed*.12f);
    const FVector Tangent = Route->GetDirectionAtDistanceAlongSpline(Distance,ESplineCoordinateSpace::World);
    const FVector Right(-Tangent.Y,Tangent.X,0);
    const float OffsetM = FVector::DotProduct(GetActorLocation()-Nearest,Right)*.01f;
    const FVector Travel = Speed > 2.f ? GetVelocity().GetSafeNormal2D() : GetActorForwardVector();
    const float HeadingError = SignedAngle(Travel,Tangent);
    const float Correction = FMath::Atan2(-1.05f*OffsetM,FMath::Max(5.f,Speed));
    const float DesiredYawRate = Speed*Bend + 1.5f * (HeadingError + Correction);
    const float YawError = DesiredYawRate - GetMesh()->GetPhysicsAngularVelocityInRadians().Z;
    // On the race tires both lateral demand and grip scale with TireGrip.
    // Ease off near the shoulder of the initial, steeper slip response.
    const float FrontLimit = Race ? 1.6f : FMath::Max(1.f,2.6f*TireGrip);
    const float RearLimit = Race ? 1.4f : FMath::Max(1.f,2.2f*TireGrip);
    const bool Sliding = Driver.FrontSlipDeg > FrontLimit || Driver.RearSlipDeg > RearLimit;
    const float WheelAngle = FMath::RadiansToDegrees(FMath::Atan(Driver.WheelbaseM * Bend));
    const float FeedForward = Driver.SteeringMap ? Driver.SteeringMap->CommandForMeanAngle(WheelAngle,Speed,MaxSteeringDeg) : 3.2f*Bend;
    // Stop winding on lock once the front axle is sliding. Bleed the correction
    // on exit so the car can immediately use the following straight.
    if (Speed>2.f && !(Driver.FrontSlipDeg>FrontLimit && YawError*Steering>0))
        Driver.SteeringTrim = FMath::Clamp(Driver.SteeringTrim + 1.25f*YawError*Delta,-.55f,.55f);
    Driver.SteeringTrim *= FMath::Exp(-Delta*(FMath::Abs(Bend)<.002f ? 2.5f : .45f));
    const float Steer = FMath::Clamp(FeedForward + Driver.SteeringTrim + 1.6f*YawError,-1.f,1.f);
    const bool OffLine = CrossTrackErrorM > 2.5f || FMath::Abs(HeadingError) > .35f;
    Driver.Response = ELimitResponse::Push;
    if (Speed > 4.f) {
        if (Contacts < 3) Driver.Response = ELimitResponse::ContactLoss;
        else if (Driver.RearSlipDeg > RearLimit && Driver.RearSlipDeg/RearLimit > Driver.FrontSlipDeg/FrontLimit)
            Driver.Response = ELimitResponse::RearSlip;
        else if (Driver.FrontSlipDeg > FrontLimit) Driver.Response = ELimitResponse::FrontSlip;
        else if (Wheelspin > 2.5f) Driver.Response = ELimitResponse::Wheelspin;
        else if (OffLine) Driver.Response = ELimitResponse::Rejoin;
    }
    if (Driver.IsBackingOff())
        Driver.PaceScale = FMath::Max(.45f, Driver.PaceScale - Delta*.38f);
    else if (Contacts == 4 && Speed*Speed*FMath::Abs(Bend) > 1.f)
        Driver.PaceScale = FMath::Min(.99f, Driver.PaceScale + Delta*.055f);

    // Brake in time for the tightest upcoming section using v² = vc² + 2 a d.
    // Reserve some of the friction budget for steering during corner entry.
    const float LateralBudget = GripAccel * Driver.PaceScale;
    const float BrakingBudget = FMath::Max(1.f,FMath::Min(GripAccel*.65f,
        1.65f*(FrontBrakeTorqueNm+RearBrakeTorqueNm)/(.325f*VehicleMassKg)));
    constexpr float StraightCapMps = 36.f;
    float TargetSquared = FMath::Square(StraightCapMps);
    const float Horizon = Speed*Speed / (2.f*BrakingBudget) + Speed*.3f + 15.f;
    for (float AheadM = 0; AheadM <= FMath::Min(Length*.01f,Horizon)+4.f; AheadM+=4.f) {
        const float K = FMath::Abs(Curvature(AheadM));
        if (K < .0005f) continue;
        const float DistanceToBrake = FMath::Max(0.f, AheadM - Speed*.42f - 4.f);
        TargetSquared = FMath::Min(TargetSquared, LateralBudget/K + 2.f*BrakingBudget*DistanceToBrake);
    }
    float Desired = FMath::Sqrt(TargetSquared);
    if (OffLine) Desired = FMath::Min(Desired, 9.f);
    TargetSpeedKmh = Desired * 3.6f;
    const float Excess = Speed - Desired;
    const float ThrottleLimit = Contacts < 3 || Wheelspin > 2.5f ? .20f : Sliding ? .35f : 1.f;
    const float ThrottleCommand = FMath::Clamp(.12f - .38f*Excess, 0.f, ThrottleLimit);
    const float BrakeCommand = FMath::Clamp(.26f*(Excess-.45f), 0.f, Sliding ? .40f : .95f);
    SetControls(ThrottleCommand,BrakeCommand,FMath::FInterpTo(Steering,Steer,Delta,9.f));
}
