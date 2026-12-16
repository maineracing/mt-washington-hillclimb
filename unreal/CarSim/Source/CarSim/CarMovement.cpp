#include "CarMovement.h"
#include "CarPhysicsLog.h"
#include "MiniRallyRoad.h"
#include "CarDirtGround.h"
#include "Midnight2026.h"
#include "HillDifferential.h"
#include "TireContact.h"
#include "CarJounceStop.h"
#include "Dom/JsonObject.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Engine/World.h"

UCarMovement::EContactModel UCarMovement::ContactModel()
{
    // Preserve the original response and a support-only control for batch tests.
    static const EContactModel Model=[] {
        FString Test;
        if (FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test) && !Test.IsEmpty()) {
            if (FParse::Param(FCommandLine::Get(),TEXT("CarLegacyContact"))) return EContactModel::Legacy;
            if (FParse::Param(FCommandLine::Get(),TEXT("CarPointContact"))) return EContactModel::Point;
        }
        return EContactModel::Rolling;
    }();
    return Model;
}

const TCHAR* UCarMovement::ContactModelName()
{
    switch (ContactModel()) {
    case EContactModel::Legacy: return TEXT("legacy_raycast_v1");
    case EContactModel::Point: return TEXT("unilateral_raycast_v1");
    default: return TEXT("unilateral_rolling_v1");
    }
}

static bool RideTestFlag(const TCHAR* Flag)
{
    FString Test;
    return FParse::Value(FCommandLine::Get(),TEXT("CarTest="),Test) && !Test.IsEmpty() &&
           FParse::Param(FCommandLine::Get(),Flag);
}

static const TireContact::FLabDamper& LabDamper()
{
    using Damper = TireContact::FLabDamper;
    static const Damper Curve=[] {
        if (RideTestFlag(TEXT("CarFixedRelief"))) return Damper::PreviousCurve(true);
        if (RideTestFlag(TEXT("CarDamperV2"))) return Damper::PreviousCurve(false);
        return Damper{};
    }();
    return Curve;
}

static bool UseLabDamper(bool Compliant)
{
    // The hill profile has its own nonlinear damper. Retain the original
    // point-contact controls and the previous rolling model for paired tests.
    static const bool Linear=RideTestFlag(TEXT("CarLinearRide"));
    return !Compliant && !Linear && UCarMovement::ContactModel()==UCarMovement::EContactModel::Rolling;
}

void UCarMovement::WriteDamperConditions(FJsonObject& Out) const
{
    if (bMidnight2026 && Handling.Compliant) {
        Out.SetBoolField(TEXT("progressive_stop"),!RideTestFlag(TEXT("CarNoJounce")));
        Out.SetNumberField(TEXT("stop_stroke_limit_cm"),CarJounce::StrokeCm);
        Out.SetNumberField(TEXT("stop_rate_factor"),CarJounce::RateFactor);
        Out.SetNumberField(TEXT("stop_damping_factor"),CarJounce::DampingFactor);
        Out.SetNumberField(TEXT("fast_bump_knee_m_s"),CarJounce::FastKneeMS);
        Out.SetNumberField(TEXT("fast_bump_slope_increment"),CarJounce::FastSlopeIncrement);
    }
    if (!UseLabDamper(bMidnight2026 && Handling.Compliant)) return;
    const auto& D=LabDamper();
    using EVersion = TireContact::FLabDamper::EVersion;
    if (D.Version!=EVersion::V3) {
        // Keep the original experiment conditions for both comparison curves.
        Out.SetStringField(TEXT("damper_model"),D.Version==EVersion::V2 ? TEXT("lab_rebound_relief_v2") : TEXT("lab_rebound_relief_v1"));
        Out.SetNumberField(TEXT("extension_slope"),D.RearExtensionSlope);
    } else {
        Out.SetStringField(TEXT("damper_model"),TEXT("lab_rebound_relief_v3"));
        Out.SetNumberField(TEXT("front_extension_slope"),D.FrontExtensionSlope);
        Out.SetNumberField(TEXT("rear_extension_slope"),D.RearExtensionSlope);
    }
    if (D.FrontReliefRatio>0.f)
        Out.SetNumberField(TEXT("front_relief_ratio"),D.FrontReliefRatio);
    Out.SetNumberField(TEXT("damper_knee_m_s"),D.KneeMS);
    Out.SetNumberField(TEXT("front_bump_slope"),D.FrontBumpSlope);
    Out.SetNumberField(TEXT("rear_bump_slope"),D.RearBumpSlope);
    Out.SetNumberField(TEXT("rebound_relief_m_s"),D.ReliefMS);
    Out.SetNumberField(TEXT("rebound_relief_slope"),D.ReliefSlope);
}

CarTires::FContact Midnight2026::SampleTread(UWorld& World, FHitResult& Center, const FVector& Start, const FVector& End,
    const FVector& Offset, const FCollisionQueryParams& Query, const FCollisionResponseParams& Channels,
    ECarTire TireType)
{
    const float Mu=Center.PhysMaterial.IsValid() ? Center.PhysMaterial->Friction : 0.f;
    if (Mu<=0.f) return {};
    const auto Middle=CarTires::Contact(TireType,Center.PhysMaterial->GetFName());
    auto Blend=Middle;
    FVector Normal=Center.Normal;
    for (float Side : {-1.f,1.f}) {
        FHitResult Edge;
        if (!World.LineTraceSingleByChannel(Edge,Start+Side*Offset,End+Side*Offset,
            ECC_WorldDynamic,Query,Channels) || !Edge.PhysMaterial.IsValid()) continue;
        // Reject vertical steps and faces that are not part of this patch.
        if (FMath::Abs(Edge.Distance-Center.Distance)>3.f || FVector::DotProduct(Edge.Normal,Center.Normal)<.98) continue;
        const auto Strip=CarTires::Contact(TireType,Edge.PhysMaterial->GetFName());
        Blend.Grip+=(Edge.PhysMaterial->Friction*Strip.Grip-Mu*Middle.Grip)/(3.f*Mu);
        Blend.Response+=(Strip.Response-Middle.Response)/3.f;
        Normal+=(Edge.Normal-Center.Normal)/3.;
    }
    Center.Normal=Normal.GetSafeNormal();
    return Blend;
}

// Probe along the steered wheel, independently of the three material strips.
// Keep the real center point for surface effects and tire friction. Only the
// distance used to position the hub changes when the tread meets a high spot.
static float RollingDistance(UWorld& World, const FHitResult& Hit, const Chaos::FSuspensionTrace& Ray,
    const FVector& Forward, float Radius, const FCollisionQueryParams& Query, const FCollisionResponseParams& Channels)
{
    const FVector Up=(Ray.Start-Ray.End).GetSafeNormal();
    auto Road=[&](const FHitResult& Result) -> TireContact::FRoad {
        const double Facing=FVector::DotProduct(Up,Result.ImpactNormal);
        if (!Result.bBlockingHit || Result.bStartPenetrating || Facing<.7) return {Result.Distance,0.f,false};
        return {Result.Distance,float(FVector::DotProduct(Forward,Result.ImpactNormal)/Facing),true};
    };
    return TireContact::RollingDepth(Radius,Road(Hit),[&](float X) {
        const FVector Offset=X*Forward;
        FHitResult Sample;
        World.LineTraceSingleByChannel(Sample,Ray.Start+Offset,Ray.End+Offset,ECC_WorldDynamic,Query,Channels);
        return Road(Sample);
    });
}

// Torque reaches the wheels after Chaos simulates the engine and gearbox, and
// before it resolves each tire's combined longitudinal and lateral contact force.
class FCarWheelSimulation final : public UChaosWheeledVehicleSimulation
{
public:
    FCarWheelSimulation(bool Race, bool Rally, bool Winter, EDirtBalance Balance, const Midnight2026::FHandling& Setup, FCarDriverAids Aids, ECarTire Tires,
        const TSharedPtr<FCarPowerReading,ESPMode::ThreadSafe>& Reading)
        : bRace(Race), bRally(Rally), bWinter(Winter), DirtBalance(Balance), Handling(Setup), TractionCut(Aids.TorqueCut(Race)), ABS(Aids.ABS), TireType(Tires), PowerReading(Reading) {}

private:
    using EContactModel = UCarMovement::EContactModel;
    const EContactModel ContactModel=UCarMovement::ContactModel();
    const bool bRace;
    const bool bRally;
    const bool bWinter;
    const EDirtBalance DirtBalance;
    float RearDisconnect=0.f;
    float LockedTread[2]={};
    bool Recovering[2]={};
    const Midnight2026::FHandling Handling;
    const bool bLabDamper=UseLabDamper(bRace && Handling.Compliant);
    const TireContact::FLabDamper Damper=LabDamper();
    const bool bUseStop=bRace && Handling.Compliant && !RideTestFlag(TEXT("CarNoJounce"));
    bool bHasTravelHistory=false;
    CarJounce::FStop Stops[4];
    const float TractionCut;
    const ECarAssist ABS;
    const ECarTire TireType;
    float ABSHold[4]={};
    float ServiceBrake=0.f;
    float LogSteer=0.f,LogLever=0.f;
    bool Handbrake=false;
    const TSharedPtr<FCarPowerReading,ESPMode::ThreadSafe> PowerReading;
    float LiftTime = 0.f;
    float Pedal = 0.f;
    float Boost = 0.f;
    float Coupling = 0.f;
    float CouplingAlpha = 0.f;
    float StepSeconds = 0.f;
    float SlowResponse = 0.f;
    float CornerResponse = 0.f;

    void ApplyInput(const FControlInputs& Inputs, float Dt) override
    {
        UChaosWheeledVehicleSimulation::ApplyInput(Inputs, Dt);
        Pedal = Inputs.ThrottleInput;
        StepSeconds=Dt;
        ServiceBrake=Inputs.ParkingEnabled ? 0.f : Inputs.BrakeInput;
        LogSteer=Inputs.SteeringInput;
        LogLever=Inputs.HandbrakeInput;
        Handbrake=Inputs.HandbrakeInput>0.f && !Inputs.ParkingEnabled;
        if (Handbrake || RearDisconnect>0.f) {
            // Open the rear drive as the lever comes up. Feed torque back in
            // progressively so the driven wheels can match road speed on release.
            RearDisconnect=Handbrake ? 1.f : FMath::Max(0.f,RearDisconnect-5.f*Dt);
        }
        if (bRace) CouplingAlpha=1.f-FMath::Exp(-Dt/Handling.CouplingSeconds);
    }

    void ApplyAerodynamics(float Dt) override
    {
        if (!bRace) {
            UChaosWheeledVehicleSimulation::ApplyAerodynamics(Dt);
            return;
        }
        // The baked mountain uses world Z in cm above sea level. Apply drag
        // through the CG and the vertical load at the axle-weighted pressure center.
        const FTransform& Pose = VehicleState.VehicleWorldTransform;
        const float Speed = VehicleState.ForwardSpeed * .01f;
        const float Q = Midnight2026::DynamicPressure(Pose.GetLocation().Z * .01, Speed);
        AddForce(Pose.TransformVectorNoScale(FVector(-FMath::Sign(Speed)*Q*Handling.DragArea*100.f,0,0)));
        const double CenterX = -131.5 + 267.5 * Handling.FrontAero;
        AddForceAtPosition(Pose.TransformVectorNoScale(FVector(0,0,-Q*Handling.LiftArea*100.f)),
            Pose.TransformPosition(FVector(CenterX,0,0)));
    }

    float SurfaceScale[4]={1.f,1.f,1.f,1.f};
    const TCHAR* SurfaceName[4]={};
    FMiniRallyRoad::FContact ForestContact[4]{};
    float TireResponse[4]={1.f,1.f,1.f,1.f};
    float PreBarN[2]={-1.f,-1.f};

    // Neither the longitudinal profile nor a tread edge can create a contact
    // when the center ray misses, including at full droop.
    void PerformSuspensionTraces(const TArray<Chaos::FSuspensionTrace>& Traces, FCollisionQueryParams& Query,
        FCollisionResponseContainer& Response, TArray<FWheelTraceParams>& Params) override
    {
        UChaosWheeledVehicleSimulation::PerformSuspensionTraces(Traces,Query,Response,Params);
        if (Traces.Num()!=4) return;
        FCollisionResponseParams Channels;
        Channels.CollisionResponse=Response;
        auto SideQuery=Query;
        for (int32 I=0; I<4; ++I) {
            auto& Hit=WheelState.TraceResult[I];
            const FName Material=Hit.PhysMaterial.IsValid() ? Hit.PhysMaterial->GetFName() : NAME_None;
            const auto Contact=CarTires::Contact(TireType,Material);
            static const FName Gravel(TEXT("PM_LooseGravel")),Soil(TEXT("PM_OffRoad"));
            SurfaceName[I]=Material==Gravel?TEXT("gravel"):Material==Soil?TEXT("soil"):
                Material.IsNone()?TEXT("unknown"):TEXT("paved");
            SurfaceScale[I]=Contact.Grip;
            TireResponse[I]=Contact.Response;
            if (!Hit.bBlockingHit) continue;
            auto& Wheel=PVehicle->Wheels[I];
            const float Mu=Hit.PhysMaterial.IsValid() ? Hit.PhysMaterial->Friction : 0.f;
            // Use the same current material in torque limiting and tire simulation.
            if (Mu>0.f) Wheel.SetSurfaceFriction(Mu);
            if (Params[I].SweepShape!=ESweepShape::Raycast) continue;
            SideQuery.bTraceComplex=Params[I].SweepType==ESweepType::ComplexSweep;
            const FRotator Steering(0,Wheel.SteeringAngle,0);
            if (bRace && Handling.Footprint && Mu>0.f) {
                const FVector Offset=VehicleState.VehicleWorldTransform.TransformVectorNoScale(
                    Steering.RotateVector(FVector(0,Wheel.Setup().WheelWidth/3.f,0)));
                const auto Blend=Midnight2026::SampleTread(*World,Hit,Traces[I].Start,Traces[I].End,Offset,SideQuery,Channels,TireType);
                SurfaceScale[I]=Blend.Grip;
                if (ContactModel==EContactModel::Rolling) TireResponse[I]=Blend.Response;
            }
            if (ContactModel==EContactModel::Rolling) {
                const FVector Forward=VehicleState.VehicleWorldTransform.TransformVectorNoScale(Steering.Vector());
                Hit.Distance=RollingDistance(*World,Hit,Traces[I],Forward,Wheel.GetEffectiveRadius(),SideQuery,Channels);
            }
        }
        if (bRally) {
            // Loose surfaces need front bite under combined steering and drive.
            // Keep the rear peak available but build up to it at more slip.
            const auto& Wheels=PVehicle->Wheels;
            const float RearAngle=FMath::RadiansToDegrees(.5f*(FMath::Abs(Wheels[2].GetSlipAngle())+FMath::Abs(Wheels[3].GetSlipAngle())));
            // Fade extra rotation out with increasing rear slip. A lever pull
            // already breaks rear traction, so keep its own pressure curve.
            const float Steer=FMath::SmoothStep(0.f,6.f,FMath::Abs(float(Wheels[0].SteeringAngle)));
            const float Bias=DirtBalance==EDirtBalance::Stable ? 0.f :
                (DirtBalance==EDirtBalance::Loose ? 1.f : .6f)*(1.f-RearDisconnect)*Steer;
            const float PowerBias=Bias*FMath::SmoothStep(.15f,.52f,Pedal);
            const float Recovery=FMath::SmoothStep(3.f+PowerBias,9.f+3.f*PowerBias,RearAngle);
            // The Lab car uses linear tires. Let the unloaded front axle
            // relax as the driver unwinds lock while the rear is still out.
            const float Unwind=!bRace && DirtBalance!=EDirtBalance::Stable ?
                (1.f-Steer)*FMath::SmoothStep(2.f,7.f,RearAngle) : 0.f;
            for (int32 I=0; I<4; ++I) {
                const auto& Ground=WheelState.TraceResult[I];
                if (Ground.bBlockingHit) {
                    if(PowerReading->MiniRallyRoad){
                        ForestContact[I]=PowerReading->MiniRallyRoad->Contact(Ground.ImpactPoint);
                        SurfaceScale[I]*=ForestContact[I].Grip;
                        TireResponse[I]*=FMath::Sqrt(ForestContact[I].Grip);
                    }
                    const float Wet=DirtGround::Wetness(Ground.ImpactPoint);
                    if(bWinter)SurfaceName[I]=Wet>.5f?TEXT("ice"):TEXT("snow");
                    else if(Wet>.5f)SurfaceName[I]=TEXT("water");
                    // Both the torque limiter and the contact solver see the
                    // reduced grip. A single wet wheel must not slide the axle.
                    if (bWinter) {
                        // Packed snow gives way to exposed ice at the same shorelines.
                        SurfaceScale[I]*=FMath::Lerp(.66f,.16f,Wet);
                        TireResponse[I]*=FMath::Lerp(.78f,.28f,Wet);
                    } else {
                        SurfaceScale[I]*=1.f-Wet*(.25f+.18f*FMath::SmoothStep(400.f,2200.f,FMath::Abs(float(VehicleState.ForwardSpeed))));
                        TireResponse[I]*=1.f-.23f*Wet;
                    }
                }
                if (I<2) {
                    SurfaceScale[I]*=FMath::Lerp(bRace ? 1.09f : 1.045f,1.f,Recovery)+Bias*(.22f-.10f*Recovery);
                    SurfaceScale[I]*=1.f-.13f*Unwind;
                    TireResponse[I]*=1.08f+.20f*Bias*(1.f-Recovery);
                } else {
                    TireResponse[I]*=FMath::Lerp((bRace ? .58f : .85f)-.11f*PowerBias,1.04f,Recovery);
                    SurfaceScale[I]*=1.f+(bRace ? .04f : .17f)*Recovery+.17f*Bias-.05f*PowerBias*(1.f-Recovery);
                }
            }
        }
    }

    // Link the two front springs without changing net support. A force on
    // one corner has an equal and opposite reaction at the other corner.
    void ApplyFrontBar(float Dt, const float (&Travel)[2], const float (&Support)[2])
    {
        if (Handling.BarRate<=0.f || !PVehicle->Wheels[0].InContact() || !PVehicle->Wheels[1].InContact()) return;
        auto& Left=PVehicle->Suspension[0];
        auto& Right=PVehicle->Suspension[1];
        const float DL=Left.Setup().CompressionDamping, DR=Right.Setup().CompressionDamping;
        if (DL<=0.f || DR<=0.f) return;
        // Rate in N/m times cm yields kg cm/s². Never pull a wheel off the road.
        const float Bar=FMath::Clamp(Handling.BarRate*(Travel[0]-Travel[1]),-Support[0],Support[1]);
        Left.SetLastDisplacement(Left.GetLastDisplacement()-Bar*Dt/DL);
        Right.SetLastDisplacement(Right.GetLastDisplacement()+Bar*Dt/DR);
    }

    void ApplySuspensionForces(float Dt, TArray<FWheelTraceParams>& Params) override
    {
        PreBarN[0]=PreBarN[1]=-1.f;
        const bool Compliant=bRace && Handling.Compliant;
        const bool Unilateral=ContactModel!=EContactModel::Legacy;
        if ((Compliant || Unilateral) && Dt>0.f && PVehicle->Suspension.Num()==4) {
            float Travel[2]={}, Support[2]={};
            for (int32 I=0; I<PVehicle->Suspension.Num(); ++I) {
                auto& Spring=PVehicle->Suspension[I];
                auto& Wheel=PVehicle->Wheels[I];
                if (!Wheel.InContact()) {
                    // Re-contact starts from full extension, not the last loaded pose.
                    Spring.SetLastDisplacement(0.f);
                    Stops[I]={};
                    continue;
                }
                const auto& Config=Spring.Setup();
                const float Gap=WheelState.TraceResult[I].Distance-Config.RaycastSafetyMargin-Wheel.GetEffectiveRadius();
                const float X=Config.MaxLength-FMath::Max(0.f,Gap);
                if (!Compliant) {
                    const float Last=Spring.GetLastDisplacement();
                    const float K=Config.SpringRate, C=Config.CompressionDamping;
                    Spring.SetLastDisplacement(bLabDamper
                        ? Damper.PreviousForStep(X,Last,K,C,Dt,I<2)
                        : TireContact::LimitRebound(X,Last,K,C,Dt));
                    continue;
                }
                // A fresh vehicle can start with loaded wheels. Initial travel
                // is a position, not movement from full extension in one tick.
                // A real airborne step above still seeds zero for touchdown.
                if (bUseStop && !bHasTravelHistory) Spring.SetLastDisplacement(X);
                const float V=(X-Spring.GetLastDisplacement())/Dt; // cm/s, positive on bump
                const float Knee=100.f*Handling.KneeMS;
                const float Slope=V>=0.f ? Handling.BumpSlope : Handling.ExtensionSlope;
                float Effective=V-(1.f-Slope)*FMath::Sign(V)*FMath::Max(0.f,FMath::Abs(V)-Knee);
                // A softer initial spring rate gives extra droop. Above the knee
                // subtract the entire extra travel, preserving loaded ride height.
                const float Extra=Handling.TenderCm;
                const float Fraction=FMath::Clamp(X/(Extra+Handling.TransitionCm),0.f,1.f);
                const float D=Config.CompressionDamping; // both directions equal in this setup
                if (D<=0.f) continue;
                Effective*=FMath::Lerp(FMath::Sqrt(Handling.TransitionCm/(Extra+Handling.TransitionCm)),1.f,Fraction);
                Effective-=Config.SpringRate*Extra*Fraction/D;
                // Gap still measures road approach after Chaos has clamped
                // spring travel. Include the stop in the same wheel reaction
                // before the bar, chassis and tire capacity are evaluated.
                if (bUseStop) {
                    const float Stop=Stops[I].Force(Gap,Config.MaxLength,Config.SpringRate,D,Dt,bHasTravelHistory);
                    Effective+=Stop/D+CarJounce::ExtraSpeed(V);
                }
                // A massless contact patch can only push on the pavement.
                Effective=FMath::Max(Effective,-X*Config.SpringRate/D);
                // Encode only this step's damper velocity. Chaos measures the real
                // displacement again and stores it for the next step. The spring,
                // geometry, wheel load and chassis force share the same solution.
                if (Effective!=V) Spring.SetLastDisplacement(X-Effective*Dt);
                if (I<2) {
                    Travel[I]=X;
                    Support[I]=FMath::Max(0.f,X*Config.SpringRate+Effective*D);
                    PreBarN[I]=Support[I]*.01f;
                }
            }
            bHasTravelHistory=true;
            if (Compliant) ApplyFrontBar(Dt,Travel,Support);
        }
        UChaosWheeledVehicleSimulation::ApplySuspensionForces(Dt,Params);
        // Rounding the one-step displacement can leave a sub-centinewton
        // negative residual. Do not pass that on as available tire grip.
        if (Compliant || Unilateral)
            for (auto& Wheel : PVehicle->Wheels)
                if (Wheel.GetWheelLoadForce()<0.f) Wheel.SetWheelLoadForce(0.f);
    }

    float DrivenRPM()
    {
        float Rpm=0.f;
        for (auto& Wheel : PVehicle->Wheels) {
            float Speed=FMath::Abs(Wheel.GetWheelRPM());
            // Under combined braking and cornering Chaos can wind a wheel
            // almost to rest. Estimate clutch speed from the road in that case.
            if (Handling.RoadShifts && Wheel.InContact() && Wheel.GetSlipMagnitude()<-100.f &&
                Wheel.GetRoadSpeed()>0.f && Wheel.GetEffectiveRadius()>0.f)
                Speed=Chaos::OmegaToRPM(Wheel.GetRoadSpeed()/Wheel.GetEffectiveRadius());
            Rpm+=.25f*Speed;
        }
        return Rpm;
    }

    void PrepareDownshift(float WheelRPM)
    {
        auto& Box=PVehicle->GetTransmission();
        const int32 Gear=Box.GetCurrentGear();
        if (Gear<2 || Box.Setup().TransmissionType!=Chaos::ETransmissionType::Automatic ||
            Box.IsCurrentlyChangingGear() || VehicleState.bVehicleInAir || VehicleState.ForwardSpeed<=0.f) return;
        // Normal automatic shifts wait for *all* slip to clear. Allow a
        // rev-safe downshift during braking slip, never under powered spin.
        int Grounded=0;
        for (auto& Wheel : PVehicle->Wheels) {
            if (!Wheel.InContact()) continue;
            ++Grounded;
            if (Wheel.GetSlipMagnitude()>100.f) return;
        }
        const float Threshold=Gear==2 ? Handling.FirstDownRPM : 5150.f;
        if (Grounded>=3 && WheelRPM*Box.GetGearRatio(Gear)<Threshold &&
            WheelRPM*Box.GetGearRatio(Gear-1)<Box.Setup().ChangeUpRPM-300.f)
            Box.SetGear(Gear-1);
    }

    void ProcessMechanicalSimulation(float Dt) override
    {
        if (bRace && PVehicle->HasEngine() && PVehicle->HasTransmission()) {
            auto& Engine = PVehicle->GetEngine();
            auto& Box = PVehicle->GetTransmission();
            const float WheelRPM=DrivenRPM();
            if (Handling.RoadShifts && PVehicle->Wheels.Num()==4) PrepareDownshift(WheelRPM);
            const float Spool = FMath::SmoothStep(2600.f,5200.f,Engine.GetEngineRPM());
            float Demand = Spool * FMath::Max(.75f,FMath::SmoothStep(.1f,.65f,Pedal));
            float Tau = Demand>Boost ? .12f : .32f;
            if (Handling.Response) {
                // Exhaust energy falls during a long lift. Brief lifts and
                // ignition cuts keep shaft speed without requesting wheel torque.
                LiftTime=Pedal<.25f ? LiftTime+Dt : 0.f;
                const float Hold=1.f-FMath::SmoothStep(.10f,.50f,LiftTime);
                const float Load=FMath::SmoothStep(.12f,.72f,Pedal);
                Demand=Spool*(.45f+.55f*Load);
                if (Box.IsCurrentlyChangingGear()) Demand=FMath::Min(Demand,Boost);
                Tau=Demand>Boost ? FMath::Lerp(.18f,.085f,Spool) : FMath::Lerp(.30f,1.f,Hold);
            }
            Boost = FMath::Lerp(Boost,Demand,1.f-FMath::Exp(-Dt/Tau));
            PowerReading->Publish(Boost,Pedal);
            Engine.SetMaxTorque(Midnight2026::TorqueNm * (1.f-.42f*FMath::Max(0.f,Spool-Boost)) *
                Midnight2026::TorqueScale(VehicleState.VehicleWorldTransform.GetLocation().Z * .01));
            // During a neutral torque cut, match revs toward the incoming gear.
            const int32 Gear = Box.GetTargetGear();
            if (Gear > 0 && PVehicle->Wheels.Num() == 4) {
                float Rpm=WheelRPM*Box.GetGearRatio(Gear);
                // Approximate a slipping launch clutch under high first-gear demand.
                if (Gear == 1) Rpm = FMath::Max(Rpm, 7000.f * FMath::SmoothStep(.5f,1.f,Pedal));
                const float Target = Chaos::RPMToOmega(FMath::Clamp(Rpm,1500.f,Midnight2026::Redline));
                Engine.SetEngineOmega(FMath::Lerp(Engine.GetEngineOmega(),Target,1.f-FMath::Exp(-Dt/.028f)));
                if (Box.IsOutOfGear()) Engine.SetThrottle(0.f);
            }
        }
        UChaosWheeledVehicleSimulation::ProcessMechanicalSimulation(Dt);
    }

    float PowerAtLock=0.f;
    float RearSlide=0.f;

    // Convert 1.1 m/s of excess tread speed into torque above the last
    // contact load using the same inertia and integration interval as Chaos.
    float TurnDriveLimit(const Chaos::FSimpleWheelSim& Wheel) const
    {
        const float Radius=Wheel.GetEffectiveRadius();
        const float SlipTorque=110.f*Wheel.Inertia/FMath::Max(.001f,Radius*StepSeconds);
        return Wheel.AvailableGrip*Radius+SlipTorque;
    }

    // A deliberate first-gear turn after a spin. Once committed, allow the
    // driver to carry the slide through broadside, then restore normal drive.
    bool TurnAround(const FControlInputs& Inputs, bool Power, int32 Gear, const float (&Limits)[4])
    {
        const float Alignment=PowerReading->HillAlignment.Load();
        const float Speed=VehicleState.VehicleWorldVelocity.Size2D()*.036f;
        const float Lock=FMath::Abs(Inputs.SteeringInput);
        const bool Turning=PowerAtLock>0.f;
        PowerAtLock=0.f;
        if (!Power || Gear!=1 || VehicleState.bVehicleInAir || FMath::Min(Lock,Inputs.ThrottleInput)<(Turning ? .70f : .90f) ||
            Speed>(Turning ? 22.f : 11.f) || Alignment>(Turning ? .98f : .10f)) return false;

        PowerAtLock=1.f;
        auto& W=PVehicle->Wheels;
        const int32 Inside=Inputs.SteeringInput>0.f ? 1 : 0;
        const int32 Outside=1-Inside;
        // Pivot on the inside brakes. The outside front pulls the nose
        // around while the outside rear takes the excess drive.
        for (int32 Axle : {0,2}) {
            auto& Inner=W[Axle+Inside];
            auto& Outer=W[Axle+Outside];
            const float Demand=Inner.GetDriveTorque()+Outer.GetDriveTorque();
            const float Cap=Chaos::TorqueMToCm(Inner.MaxBrakeTorque);
            Inner.SetDriveTorque(0.f);
            if (Inner.BrakeEnabled) Inner.SetBrakeTorque(FMath::Min(Cap,Demand));
            if (Axle==0) {
                const float Pull=.70f-.52f*FMath::SmoothStep(2.f,6.f,Speed);
                Outer.SetDriveTorque(FMath::Min(Demand,Pull*Limits[Outside]));
            } else {
                Outer.SetDriveTorque(Demand);
                LimitDrive(Outer,TurnDriveLimit(Outer));
            }
        }
        return true;
    }

    void BalanceBrakes(const FControlInputs& Inputs)
    {
        if (Handling.Proportion<=0.f || Inputs.BrakeInput<=Handling.BiasStart || Inputs.HandbrakeInput ||
            Inputs.ParkingEnabled || VehicleState.ForwardSpeed<500.f || PVehicle->Wheels.Num()!=4) return;
        auto& W=PVehicle->Wheels;
        const float Front=W[0].GetWheelLoadForce()+W[1].GetWheelLoadForce();
        const float Rear=W[2].GetWheelLoadForce()+W[3].GetWheelLoadForce();
        if (Front+Rear<1.f) return;
        // Move part of the service demand forward as the rear unloads.
        // Limit transfer to the base service range before adding race brake assist.
        const float F=W[0].GetBrakeTorque(), R=W[2].GetBrakeTorque();
        // The rear can be light well before a large pedal request, especially
        // with engine braking. Blend in the same capped transfer earlier.
        const float Gain=Handling.Proportion*FMath::SmoothStep(Handling.BiasStart,Handling.BiasFull,Inputs.BrakeInput);
        const float Want=Gain*((F+R)*Front/(Front+Rear)-F);
        const float Room=Chaos::TorqueMToCm(W[0].MaxBrakeTorque*(1.f-Inputs.BrakeInput));
        const float Cap=Chaos::TorqueMToCm(W[2].MaxBrakeTorque*Inputs.BrakeInput*.35f);
        const float Move=FMath::Max(0.f,FMath::Min3(Want,Room,Cap));
        // Additional front pressure for firm straight-line stops. Fade it
        // out with steering lock and at parking speed. The rear stays on
        // the normal balance map and Chaos still applies ABS per wheel.
        const float Assist=Handling.FrontBrakeGain*FMath::SmoothStep(.41f,.60f,Inputs.BrakeInput)*
            (1.f-FMath::SmoothStep(.10f,.50f,FMath::Abs(Inputs.SteeringInput)))*
            FMath::SmoothStep(500.f,900.f,VehicleState.ForwardSpeed);
        const float Extra=Chaos::TorqueMToCm(W[0].MaxBrakeTorque*Inputs.BrakeInput*Assist);
        if (Move>0.f || Extra>0.f) for (int32 I=0; I<4; ++I)
            W[I].SetBrakeTorque(W[I].GetBrakeTorque()+(I<2 ? Move+Extra : -Move),W[I].bEngineBraking);
    }

    void ProcessSteering(const FControlInputs& Inputs) override
    {
        UChaosWheeledVehicleSimulation::ProcessSteering(Inputs);
        if (RearDisconnect>0.f && PVehicle->Wheels.Num()==4) {
            for (int32 I=2; I<4; ++I) {
                auto& Wheel=PVehicle->Wheels[I];
                Wheel.SetDriveTorque(Wheel.GetDriveTorque()*(1.f-RearDisconnect));
            }
        }
        if (bRace) {
            BalanceBrakes(Inputs);
            // Limit applied torque before Chaos computes excess spin. Leave room
            // for each tire's measured lateral demand from the previous substep.
            const int32 Gear = PVehicle->GetTransmission().GetCurrentGear();
            if (PVehicle->Wheels.Num()!=4) return;
            auto& W=PVehicle->Wheels;
            const float LoadL=W[0].GetWheelLoadForce()+W[2].GetWheelLoadForce();
            const float LoadR=W[1].GetWheelLoadForce()+W[3].GetWheelLoadForce();
            const float Transfer=FMath::Abs(LoadL-LoadR)/FMath::Max(1.f,LoadL+LoadR);
            const float Turn=FMath::SmoothStep(.10f,.45f,Transfer);
            // Blend back to the braking calibration as combined demand rises.
            // Extra outside grip under heavy trail braking unloads the inside rear.
            const float Release=1.f-FMath::SmoothStep(.05f,.35f,Inputs.BrakeInput);
            SlowResponse=Release*(1.f-FMath::SmoothStep(2000.f,3000.f,FMath::Abs(VehicleState.ForwardSpeed)));
            CornerResponse=SlowResponse*Turn;
            // Keep the standing launch limit. Ease it between 9 and 17 m/s
            // in second, and in proportion to lateral load transfer in first.
            const float Rolling=FMath::SmoothStep(900.f,1700.f,VehicleState.ForwardSpeed);
            const float DriveCap=1.065f+Handling.RollingDriveGain*Rolling*(Gear==2 ? 1.f : Turn);
            float Limits[4];
            for (int32 I=0; I<4; ++I) {
                auto& Wheel=PVehicle->Wheels[I];
                const float Grip = Wheel.GetWheelLoadForce()*Wheel.GetSurfaceFriction()*Wheel.FrictionMultiplier*SurfaceScale[I]*
                    Handling.Grip(Wheel.GetWheelLoadForce()*.01f,I<2,CornerResponse);
                const float Lateral = FMath::Min(.98f*Grip,float(FMath::Abs(Wheel.GetForceFromFriction().Y)));
                const float Drive = FMath::Sqrt(FMath::Max(0.f,Grip*Grip-Lateral*Lateral));
                // The combined tire force budget always takes precedence.
                const float Available = Gear==1 || Gear==2 ?
                    FMath::Min(Drive,DriveCap*Wheel.GetWheelLoadForce()) : Drive;
                Limits[I]=Available*Wheel.Setup().WheelRadius*.97f;
            }
            const float Front=W[0].GetDriveTorque()+W[1].GetDriveTorque();
            const float Rear=W[2].GetDriveTorque()+W[3].GetDriveTorque();
            const bool Power=Gear>0 && Front>0.f && Rear>0.f && Inputs.ThrottleInput>0.f &&
                Inputs.BrakeInput<.01f && !Inputs.HandbrakeInput && !Inputs.ParkingEnabled;
            if (TurnAround(Inputs,Power,Gear,Limits)) return;
            // Engage progressively as one side runs out of traction. A symmetric
            // straight launch retains the original nominal split and launch control.
            const float Left=Limits[0]+Limits[2], Right=Limits[1]+Limits[3];
            const float Imbalance=FMath::Abs(Left-Right)/FMath::Max(1.f,Left+Right);
            const float Target=Power ? FMath::SmoothStep(.25f,.65f,Imbalance) : 0.f;
            Coupling=FMath::Lerp(Coupling,Target,CouplingAlpha);
            if (Power && Coupling>.001f &&
                (Handling.FrontLockNm>0.f || Handling.RearLockNm>0.f || Handling.CenterLockNm>0.f)) {
                const auto Drive=HillDifferential::Allocate({{Limits[0],Limits[1]},{Limits[2],Limits[3]}},Front,Rear,
                    Chaos::TorqueMToCm(Handling.FrontLockNm*Coupling),Chaos::TorqueMToCm(Handling.RearLockNm*Coupling),
                    Chaos::TorqueMToCm(Handling.CenterLockNm*Coupling),TractionCut);
                W[0].SetDriveTorque(Drive.Front.Left);
                W[1].SetDriveTorque(Drive.Front.Right);
                W[2].SetDriveTorque(Drive.Rear.Left);
                W[3].SetDriveTorque(Drive.Rear.Right);
            } else if (TractionCut>0.f) {
                for (int32 I=0; I<4; ++I) LimitDrive(W[I],Limits[I]);
            }
            return;
        }
        PowerAtLock=0.f;
        if (PVehicle->Wheels.Num()!=4 || !PVehicle->bMechanicalSimEnabled || !PVehicle->HasTransmission()
            || PVehicle->GetTransmission().GetCurrentGear()<=0 || Inputs.BrakeInput>.05f
            || Inputs.HandbrakeInput || Inputs.ParkingEnabled) return;

        const float SpeedKmh=VehicleState.VehicleWorldVelocity.Size2D()*.036f;
        const float LowSpeed=1.f-FMath::SmoothStep(24.f,40.f,SpeedKmh);
        const float Lock=FMath::SmoothStep(.72f,.96f,FMath::Abs(Inputs.SteeringInput));
        const float Power=FMath::SmoothStep(.76f,.98f,Inputs.ThrottleInput);
        PowerAtLock=LowSpeed*Lock*Power;
        if (PowerAtLock<=0.f) return;

        // Unload the front drive under power at full lock so it can steer. Each
        // rear wheel receives the torque taken from the front on the same side.
        for (int32 Side=0; Side<2; ++Side) {
            auto& Front=PVehicle->Wheels[Side];
            auto& Rear=PVehicle->Wheels[Side+2];
            const float Torque=.46f*PowerAtLock*Front.GetDriveTorque();
            Front.SetDriveTorque(Front.GetDriveTorque()-Torque);
            Rear.SetDriveTorque(Rear.GetDriveTorque()+Torque);
        }
        // Tight-turn torque vectoring drives the outside tires and lets the
        // inside rear brake resist forward travel through its contact patch.
        const int32 Inside=Inputs.SteeringInput>0.f ? 1 : 0;
        for (int32 Axle : {0,2}) {
            auto& Inner=PVehicle->Wheels[Axle+Inside];
            auto& Outer=PVehicle->Wheels[Axle+1-Inside];
            const float Bias=.75f*PowerAtLock*Inner.GetDriveTorque();
            Inner.SetDriveTorque(Inner.GetDriveTorque()-Bias);
            Outer.SetDriveTorque(Outer.GetDriveTorque()+Bias);
            if (Axle==2 && Inner.BrakeEnabled) {
                const float Limit=Chaos::TorqueMToCm(Inner.MaxBrakeTorque);
                Inner.SetBrakeTorque(FMath::Min(Inner.GetBrakeTorque()+Bias,Limit));
            }
        }
    }

    void LimitDrive(Chaos::FSimpleWheelSim& W,float Limit) const
    {
        const float Demand=W.GetDriveTorque();
        const float Cap=FMath::Clamp(Demand,-Limit,Limit);
        W.SetDriveTorque(TractionCut==1.f ? Cap : FMath::Lerp(Demand,Cap,TractionCut));
    }

    void SolveTires(float Dt)
    {
        // ApplyInput supplies fresh brake pressure every step. High uses the
        // native grip cap immediately. Lower levels allow a brief slip pulse
        // before engaging the cap, with a short hold to prevent chatter.
        const float Threshold=ABS==ECarAssist::High ? .08f : ABS==ECarAssist::Medium ? .15f : .25f;
        float PreviousOmega[4]={};
        bool Regulate[4]={};
        const bool TightTurn=!bRace && PowerAtLock>.9f &&
            VehicleState.VehicleWorldVelocity.Size2D()*.036f<(RearSlide>.2f ? 22.f : 11.f);
        for (int32 I=0; I<4; ++I) {
            auto& W=PVehicle->Wheels[I];
            if (!bRace && TractionCut>0.f) {
                const float Grip=W.GetWheelLoadForce()*W.GetSurfaceFriction()*W.FrictionMultiplier;
                if (TightTurn) {
                    // Let the front pull against full lock. Only the driven
                    // rear tire needs additional slip to bring the tail round.
                    LimitDrive(W,I<2 ? .97f*Grip*W.GetEffectiveRadius() : TurnDriveLimit(W));
                } else {
                    const float Side=FMath::Min(.98f*Grip,float(FMath::Abs(W.GetForceFromFriction().Y)));
                    LimitDrive(W,.97f*W.GetEffectiveRadius()*FMath::Sqrt(FMath::Max(0.f,Grip*Grip-Side*Side)));
                }
            }
            // The hydraulic lever bypasses the rear service-brake modulator.
            // Chaos checks this flag again inside the contact solver.
            W.ABSEnabled=ABS!=ECarAssist::Off && !(Handbrake && W.HandbrakeEnabled);
            if (!W.ABSEnabled || ServiceBrake<=0.f || (Handbrake && W.HandbrakeEnabled) ||
                W.bEngineBraking || !W.InContact() || FMath::Abs(W.GetRoadSpeed())<150.f ||
                W.GetBrakeTorque()<=FMath::Abs(W.GetDriveTorque())) {
                ABSHold[I]=0.f;
                continue;
            }
            PreviousOmega[I]=W.GetAngularVelocity();
            Regulate[I]=true;
            W.ABSEnabled=ABS==ECarAssist::High || ABSHold[I]>0.f;
            if (ABSHold[I]>0.f) {
                // Ease pressure toward the torque the contact actually carried.
                // Chaos already shares grip between braking and cornering.
                const float Carried=FMath::Abs(W.GetForceFromFriction().X)*W.GetEffectiveRadius();
                W.SetBrakeTorque(FMath::Lerp(W.GetBrakeTorque(),FMath::Min(Carried,W.GetBrakeTorque()),.12f));
                ABSHold[I]=FMath::Max(0.f,ABSHold[I]-Dt);
            }
        }
        if (TightTurn && TractionCut>0.f) {
            // The pad's rear drive is already limited to the requested slip.
            // A second, straight-line cap would prevent the tire sharing its
            // grip between the drive force and the lateral slide.
            TGuardValue<bool> Left(PVehicle->Wheels[2].TractionControlEnabled,false);
            TGuardValue<bool> Right(PVehicle->Wheels[3].TractionControlEnabled,false);
            UChaosWheeledVehicleSimulation::ApplyWheelFrictionForces(Dt);
        } else {
            UChaosWheeledVehicleSimulation::ApplyWheelFrictionForces(Dt);
        }
        for (int32 I=0; I<4; ++I) {
            auto& W=PVehicle->Wheels[I];
            if (!Regulate[I] || !W.InContact()) continue;
            if (ABSHold[I]>0.f) W.bABSActivated=true;
            // Chaos decays wheel speed by 10% on every combined-force clip,
            // even with its straight-line ABS cap engaged. During a release
            // the contact can spin the wheel back up, limited by tire torque
            // and wheel inertia. Leave the solved chassis forces untouched.
            const float Road=W.GetRoadSpeed();
            if (!W.bClipping || FMath::Abs(Road)<150.f || -W.GetSlipMagnitude()/Road<=Threshold) continue;
            ABSHold[I]=.065f;
            W.bABSActivated=true;
            const float Sign=FMath::Sign(Road);
            const float Radius=W.GetEffectiveRadius();
            const float Recovery=FMath::Abs(W.GetForceFromFriction().X)*Radius*Dt/W.Inertia;
            const float Target=(1.f-Threshold)*FMath::Abs(Road)/Radius;
            const float Omega=FMath::Min(Target,Sign*PreviousOmega[I]+Recovery);
            const float Delta=Sign*FMath::Max(0.f,Omega-Sign*W.GetAngularVelocity());
            W.SetAngularVelocity(W.GetAngularVelocity()+Delta);
            W.SetAngularPosition(FMath::Fmod(W.GetAngularPosition()+Delta*Dt,2.f*PI));
        }
    }

    struct FRearContact
    {
        float Omega=0.f;
        float Brake=0.f;
        float Drive=0.f;
        bool EngineBrake=false;
        bool Active=false;
    };

    // A locked rear tire skates along its local velocity. Bias the force demand
    // against that motion before Chaos limits combined grip. Keep full lever
    // torque at the hub even when only part of the drag is longitudinal.
    float SnowSkidTorque(Chaos::FSimpleWheelSim& W,const FVector& Velocity,float Torque,float Slip) const
    {
        const float Speed=Velocity.Size2D();
        const float Angle=Chaos::FVehicleUtility::CalculateSlipAngle(Velocity.Y,Velocity.X);
        // Restore sideways resistance as the tire plows across the snow.
        // On release, fade the remaining correction as the tread catches up.
        const float Skid=Handbrake ? FMath::Lerp(1.f,.375f,FMath::SmoothStep(2.f,12.f,FMath::RadiansToDegrees(Angle))) :
            .20f*FMath::SmoothStep(.05f,.50f,Slip);
        const float Blend=FMath::SmoothStep(80.f,250.f,Speed)*Skid;
        if(Blend<=0.f)return Torque; // Let the normal stop solver handle walking speed.
        const float Side=Torque/W.GetEffectiveRadius()*FMath::Abs(Velocity.Y)/Speed;
        // The Lab uses a linear slope. The road car uses a force curve in degrees.
        const auto& Curve=W.Setup().LateralSlipGraph;
        const float Unit=Curve.IsEmpty() ? Angle : Curve.EvaluateY(FMath::RadiansToDegrees(Angle));
        float& Scale=Curve.IsEmpty() ? W.CorneringStiffness : W.LateralSlipGraphMultiplier;
        Scale=FMath::Lerp(Scale,Unit>0.f ? Side/Unit : 0.f,Blend);
        return Torque*FMath::Lerp(1.f,float(FMath::Abs(Velocity.X)/Speed),Blend);
    }

    FRearContact PrepareRearContact(int32 I,float Dt)
    {
        auto& W=PVehicle->Wheels[I];
        bool& CatchingUp=Recovering[I-2];
        if(!W.HandbrakeEnabled || (!Handbrake && !CatchingUp) || Dt<=0.f)return {};
        const float Radius=W.GetEffectiveRadius();
        const FVector& Velocity=WheelState.LocalWheelVelocity[I]; // Rear wheels do not steer.
        const float Road=Velocity.X;
        const float Gap=FMath::Abs(Road)-FMath::Sign(Road)*W.GetWheelGroundSpeed();
        // Let the service modulator take over when the pedal is applied.
        // At walking speed the native solver also handles stopping and reversing.
        if(!Handbrake && (ServiceBrake>0.f || (W.InContact() && (FMath::Abs(Road)<80.f || Gap<5.f)))) {
            CatchingUp=false;
            return {};
        }
        const float Level=bRally ? PowerReading->RallyBrakeLevel.Load()-1 : 0;
        FRearContact Contact{W.GetAngularVelocity(),W.GetBrakeTorque(),W.GetDriveTorque(),W.bEngineBraking,true};
        const float Limit=FMath::Max(0.f,W.GetWheelLoadForce()*W.GetSurfaceFriction()*W.FrictionMultiplier*Radius);
        if(Handbrake) {
            CatchingUp=true;
            Contact.Brake*=1.f+.25f*Level;
            const float Pressure=(bRace ? 1.92f : 2.12f)+.64f*Level;
            if(W.InContact()) {
                const float Demand=FMath::Min(Contact.Brake,Pressure*Limit);
                const bool Locked=bWinter && Contact.Omega==0.f;
                W.SetBrakeTorque(Locked ? SnowSkidTorque(W,Velocity,Demand,1.f) : Demand);
            }
        } else if(W.InContact()) {
            // With the rear still turning slower than the driveline, engine
            // drag cannot hold it at zero on a low-friction surface.
            if(Contact.EngineBrake)Contact.Brake=0.f;
            // Road drag spins a released wheel back up. Send that longitudinal
            // demand through the same friction circle as the lateral force.
            // Drive assists the spin-up before it can propel the chassis.
            const float Needed=Gap*W.Inertia/(Radius*Dt)+Contact.Brake-FMath::Sign(Road)*Contact.Drive;
            if(Needed<=0.f){CatchingUp=false;return {};}
            W.SetDriveTorque(0.f);
            const float Demand=FMath::Min(Needed,.97f*Limit);
            W.SetBrakeTorque(bWinter ? SnowSkidTorque(W,Velocity,Demand,Gap/FMath::Abs(Road)) : Demand);
        }
        return Contact;
    }

    void FinishRearContact(int32 I,float Dt,const FRearContact& Contact)
    {
        if(!Contact.Active)return;
        auto& W=PVehicle->Wheels[I];
        // Integrate actual tire and hub torques together. A brake can stop
        // the wheel, but cannot drive it through zero in the opposite direction.
        const float Radius=W.GetEffectiveRadius();
        const float RoadTorque=-W.GetForceFromFriction().X*Radius;
        const float Free=Contact.Omega+(RoadTorque+Contact.Drive)*Dt/W.Inertia;
        float Omega=FMath::Sign(Free)*FMath::Max(0.f,FMath::Abs(Free)-Contact.Brake*Dt/W.Inertia);
        if(!Handbrake && W.InContact()) {
            const float Target=W.GetRoadSpeed()/Radius;
            if((Target-Contact.Omega)*(Target-Omega)<0.f)Omega=Target;
        }
        W.SetAngularPosition(FMath::Fmod(W.GetAngularPosition()+(Omega-W.GetAngularVelocity())*Dt,2.f*PI));
        W.SetAngularVelocity(Omega);
        W.SetDriveTorque(Contact.Drive);
        W.SetBrakeTorque(Contact.Brake,Contact.EngineBrake);
    }

    void CaptureStep(float Dt)
    {
        // Ratio of total force magnitudes to total available front grip.
        // An unloaded inside tire cannot dominate this reading.
        double Demand=0.,Capacity=0.;
        for(int32 I=0;I<2;++I){
            const auto& Wheel=PVehicle->Wheels[I];
            if(!Wheel.InContact() || Wheel.AvailableGrip<=0.f)continue;
            Demand+=Wheel.GetForceFromFriction().Size2D();
            Capacity+=Wheel.AvailableGrip;
        }
        PowerReading->FrontUse.Store(Capacity>0. ? float(FMath::Min(Demand/Capacity,1.)) : 0.f);
        auto& Log=*PowerReading->PhysicsLog;
        ++Log.Step;
        const double StepStart=Log.Clock;
        Log.Clock+=Dt;
        if(!Log.Enabled.Load() || Dt<=0.f)return;
        FCarPhysicsLog::FSample S{};
        // The chassis pose/velocity here precede integration of this step's forces.
        S.Time=StepStart;
        S.Step=Log.Step;
        S.Dt=Dt;
        S.Marker=Log.Marker.Exchange(0);
        S.LeverLevel=PowerReading->RallyBrakeLevel.Load();
        S.Position=VehicleState.VehicleWorldTransform.GetLocation()*.01;
        S.Velocity=VehicleState.VehicleWorldVelocity*.01;
        S.Attitude=VehicleState.VehicleWorldTransform.Rotator();
        S.AngularDeg=VehicleState.VehicleWorldAngularVelocity*(180./UE_DOUBLE_PI);
        S.Throttle=Pedal;
        S.Brake=ServiceBrake;
        S.Steer=LogSteer;
        S.Lever=LogLever;
        S.Rpm=PVehicle->GetEngine().GetEngineRPM();
        S.Torque=PVehicle->GetEngine().GetEngineTorque();
        S.Gear=PVehicle->GetTransmission().GetCurrentGear();
        S.Boost=Boost;
        S.Coupling=Coupling;
        S.Disconnect=RearDisconnect;
        for(int32 I=0;I<4;++I) {
            const auto& W=PVehicle->Wheels[I];
            const FVector F=W.GetForceFromFriction()*.01;
            const bool Hit=W.InContact();
            S.Wheels[I]={W.GetWheelGroundSpeed()*.01f,W.GetRoadSpeed()*.01f,W.GetSkidMagnitude()*.01f,
                FMath::RadiansToDegrees(W.GetSlipAngle()),Hit?PVehicle->Suspension[I].GetLastDisplacement():0.f,
                W.GetWheelLoadForce()*.01f,float(F.X),float(F.Y),W.AvailableGrip*.01f,
                Chaos::TorqueCmToM(W.GetBrakeTorque()),Chaos::TorqueCmToM(W.GetDriveTorque()),
                W.SteeringAngle,W.GetSurfaceFriction(),Hit,W.bABSActivated,Hit && W.bClipping,
                Hit && SurfaceName[I]?SurfaceName[I]:TEXT("air"),
                Hit && PowerReading->MiniRallyRoad ? ForestContact[I].Grip : 0.f,ForestContact[I].WearMm,
                bool(WheelState.TraceResult[I].bBlockingHit),PVehicle->Suspension[I].GetLastDisplacement(),I<2?PreBarN[I]:-1.f};
        }
        if(!Log.Samples.Enqueue(S))++Log.Dropped;
    }

    void ApplyWheelFrictionForces(float DeltaTime) override
    {
        if (PVehicle->Wheels.Num()!=4) {
            UChaosWheeledVehicleSimulation::ApplyWheelFrictionForces(DeltaTime);
            return;
        }
        if (PowerAtLock>0.f || RearSlide>0.f) {
            auto& Left=PVehicle->Wheels[2];
            auto& Right=PVehicle->Wheels[3];
            // Build rear slip only when the tread actually spins under power.
            const float SpinSpeed=FMath::Max(Left.InContact() ? Left.GetSlipMagnitude() : 0.f,
                Right.InContact() ? Right.GetSlipMagnitude() : 0.f);
            const float Target=PowerAtLock*FMath::SmoothStep(4.f,55.f,SpinSpeed);
            const float Time=Target>RearSlide ? .07f : bRace ? .085f : .30f;
            RearSlide=FMath::Lerp(RearSlide,Target,1.f-FMath::Exp(-DeltaTime/Time));
            if (Target==0.f && RearSlide<.001f) RearSlide=0.f;
        }
        // Match the torque limiter and the contact solver. Restore each
        // multiplier afterwards so no scaling accumulates between steps.
        float Base[4], Curve[4], Stiffness[4];
        FRearContact Rear[2];
        for (int32 I=0; I<4; ++I) {
            auto& W=PVehicle->Wheels[I];
            Base[I]=W.FrictionMultiplier;
            Curve[I]=W.LateralSlipGraphMultiplier;
            Stiffness[I]=W.CorneringStiffness;
            W.LateralSlipGraphMultiplier*=TireResponse[I];
            W.CorneringStiffness*=TireResponse[I];
            if (bRally && I>=2) {
                // A clipped tire can slow even under light braking in Chaos.
                // Require firm service pressure AND measured wheel slowdown.
                // The lever bypasses ABS and retains its spin-up on release.
                const bool Dirt=TireType==ECarTire::Dirt && DirtBalance!=EDirtBalance::Stable;
                const float PedalLock=Dirt && ABS==ECarAssist::Off && !W.bEngineBraking &&
                    W.GetBrakeTorque()>FMath::Abs(W.GetDriveTorque()) ? FMath::SmoothStep(.25f,.75f,ServiceBrake) : 0.f;
                const float Road=W.GetRoadSpeed();
                const float Slip=W.InContact() && FMath::Abs(Road)>250.f ? -W.GetSlipMagnitude()/Road : 0.f;
                const float Target=(Handbrake || Recovering[I-2] ? 1.f : PedalLock)*FMath::SmoothStep(.12f,.88f,Slip);
                float& Lock=LockedTread[I-2];
                Lock=FMath::Lerp(Lock,Target,1.f-FMath::Exp(-DeltaTime/(Target>Lock ? .045f : .075f)));
                // A locked dirt tire initially skates along its path. Restore
                // lateral resistance progressively as it slides broadside.
                // Scale demand only, leaving the combined force cap intact.
                const float Angle=FMath::Abs(FMath::RadiansToDegrees(W.GetSlipAngle()));
                if (Dirt) {
                    const float Loss=FMath::Lerp(.94f,.07f,FMath::SmoothStep(2.f,12.f,Angle));
                    W.LateralSlipGraphMultiplier*=1.f-Loss*Lock;
                    W.CorneringStiffness*=1.f-Loss*Lock;
                } else {
                    W.LateralSlipGraphMultiplier*=1.f-Lock*FMath::Lerp(.47f,.07f,FMath::SmoothStep(4.f,13.f,Angle));
                    W.CorneringStiffness*=1.f-Lock*FMath::Lerp(.29f,.06f,FMath::SmoothStep(3.f,8.f,Angle));
                }
            }
            if (bRace) {
                W.LateralSlipGraphMultiplier*=Handling.LateralResponse(W.GetWheelLoadForce()*.01f,I<2,SlowResponse);
                W.FrictionMultiplier*=SurfaceScale[I]*Handling.Grip(W.GetWheelLoadForce()*.01f,I<2,CornerResponse);
                if (I>=2) {
                    const float Spin=FMath::SmoothStep(10.f,100.f,W.GetSlipMagnitude());
                    W.FrictionMultiplier*=1.f-(.12f+.41f*Spin)*RearSlide;
                    W.LateralSlipGraphMultiplier*=1.f-.93f*RearSlide;
                }
            } else {
                W.FrictionMultiplier*=SurfaceScale[I];
                if (I>=2) {
                    const float Cornering=1.f-.88f*RearSlide;
                    W.FrictionMultiplier*=1.f-.27f*RearSlide;
                    W.LateralSlipGraphMultiplier*=Cornering;
                    // Soften the pad's linear slope further as the tread spins.
                    W.CorneringStiffness*=Cornering*Cornering;
                }
            }
            if(I>=2)Rear[I-2]=PrepareRearContact(I,DeltaTime);
        }
        SolveTires(DeltaTime);
        for (int32 I=0; I<4; ++I) {
            auto& W=PVehicle->Wheels[I];
            if(I>=2)FinishRearContact(I,DeltaTime,Rear[I-2]);
            W.FrictionMultiplier=Base[I];
            W.LateralSlipGraphMultiplier=Curve[I];
            W.CorneringStiffness=Stiffness[I];
        }
        // Wheel speed includes the hydraulic lock / spin-up correction.
        // AvailableGrip and contact forces still describe this step's solve.
        CaptureStep(DeltaTime);
    }
};

TUniquePtr<Chaos::FSimpleWheeledVehicle> UCarMovement::CreatePhysicsVehicle()
{
    PowerReading=MakeShared<FCarPowerReading,ESPMode::ThreadSafe>();
    PowerReading->PhysicsLog=MakeShared<FCarPhysicsLog,ESPMode::ThreadSafe>();
    PowerReading->MiniRallyRoad=MiniRallyRoad;
    PowerReading->RallyBrakeLevel.Store(RallyBrakeLevel);
    VehicleSimulationPT=MakeUnique<FCarWheelSimulation>(bMidnight2026,bRally,bWinter,DirtBalance,Handling,DriverAids,TireType,PowerReading);
    return UChaosVehicleMovementComponent::CreatePhysicsVehicle();
}
