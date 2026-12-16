#include "WinWheelForce.h"
#include "../CarLab.h"
#include "../CarMovement.h"
#include "../MiniRallyRoad.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

FWheelForceInput FWheelForceInput::Read(const ACarPawn& Car)
{
    FWheelForceInput Input;
    const auto* Movement=CastChecked<UCarMovement>(Car.Movement());
    Input.Speed=FMath::Abs(Movement->GetForwardSpeed())*.01f;
    if(Movement->PowerReading) Input.FrontUse=Movement->PowerReading->FrontUse.Load();
    float RearLoad=0;
    static const FName Gravel(TEXT("PM_LooseGravel")), Dirt(TEXT("PM_OffRoad"));
    for (int32 I=0; I<4; ++I) {
        const auto Corner=Car.ReadCorner(I);
        if (!Corner.Valid || !Corner.InContact || Corner.LoadN<=0.f) continue;
        auto& Tire=Input.Tires[I];
        Tire.Grounded=true;
        Tire.Travel=Corner.TravelUsed;
        const auto* Wheel=Movement->Wheels[I].Get();
        Tire.StrokeM=.01f*(Wheel->SuspensionMaxRaise+Wheel->SuspensionMaxDrop);
        const auto& State=Movement->GetWheelState(I);
        const auto* Surface=State.PhysMaterial.Get();
        if (Surface && Surface->GetFName()==Gravel) Tire.Roughness=1.f;
        else if (Surface && Surface->GetFName()==Dirt) Tire.Roughness=.8f;

        if (Car.OnRally() && Car.MiniRallyRoad) {
            const auto Cell=Car.MiniRallyRoad->Contact(State.ContactPoint);
            Tire.RutMm=Cell.RutMm+Cell.WearMm;
        }
        if (I>=2) {
            // Chaos exposes slip magnitude. Recover direction from lateral
            // motion at the rear tire, including yaw, rather than steering sign.
            const auto V=Car.GetMesh()->GetPhysicsLinearVelocityAtPoint(State.ContactPoint);
            Input.RearSlip+=FMath::Sign(float(FVector::DotProduct(V,Car.GetActorRightVector())))*Corner.SlipDeg*Corner.LoadN;
            RearLoad+=Corner.LoadN;
            continue;
        }
        Input.Load+=Corner.LoadN;
        Input.Slip+=Corner.SlipDeg*Corner.LoadN;
        if (Tire.Roughness>0) Input.Loose+=Corner.LoadN;
    }
    if (RearLoad>0 && Movement->GetForwardSpeed()>0) Input.RearSlip/=RearLoad;
    else Input.RearSlip=0;
    if (Input.Load>0) {
        Input.Slip/=Input.Load;
        Input.Loose/=Input.Load;
        Input.Load/=(4.903325f*Car.VehicleMassKg);
    }
    return Input;
}

float FWheelForce::RoadForce(const FWheelForceInput& Input, float Dt)
{
    float Rough=0, Edge=0, Bump=0, Lip=0;
    for (int32 I=0; I<4; ++I) {
        const auto& Tire=Input.Tires[I];
        const auto Last=Previous[I];
        Previous[I]=Tire;
        if (!Tire.Grounded) continue;
        const float Axle=I<2 ? 1.f : .55f;
        const float Side=I%2 ? 1.f : -1.f;
        Rough+=Axle*Tire.Roughness*(1.f-.45f*FMath::SmoothStep(2.f,28.f,Tire.RutMm));
        if (!Ready) continue;

        // Use the strongest individual event. Equal left and right bumps
        // must not cancel, and two simultaneous hits must not double torque.
        if (Last.Grounded && (Tire.Roughness>0)!=(Last.Roughness>0)) {
            const float Step=Side*Axle*(Tire.Roughness>0 ? .62f : -.44f);
            if (FMath::Abs(Step)>FMath::Abs(Edge)) Edge=Step;
        }
        // Fast compression or recontact, ignoring steady cornering roll.
        if(Last.Grounded) {
            // Accumulate height change, not a clipped derivative. Crossing
            // the same lip in a single tick then has the same peak at 120 Hz.
            const float Crossing=Side*Axle*(Tire.RutMm-Last.RutMm)*.009f;
            if(FMath::Abs(Crossing)>FMath::Abs(Lip)) Lip=Crossing;
        }
        const float Rate=(Tire.Travel-Last.Travel)*Tire.StrokeM/Dt;
        const float Shock=Last.Grounded ? .44f*FMath::SmoothStep(.14f,1.05f,Rate) : .28f;
        if (Axle*Shock>FMath::Abs(Bump)) Bump=Side*Axle*Shock;
    }

    // A short kick and return, with priority for a new pavement crossing.
    constexpr float Duration=.14f;
    if (Edge!=0 || (Bump!=0 && (Hit==0 || HitAge>=Duration || FMath::Abs(Bump)>FMath::Abs(Hit)+.08f))) {
        Hit=Edge!=0 ? Edge : Bump;
        HitAge=0;
    }
    HitAge=FMath::Min(Duration,HitAge+Dt);
    const float T=HitAge/Duration;
    Impact=T<1.f ? Hit*FMath::Sin(2.f*PI*T)*(1.f-.55f*T) : 0.f;
    Groove=FMath::Clamp(Groove*FMath::Exp(-Dt/.035f)+Lip,-.26f,.26f);

    // Keep loose-surface vibration felt even with a straight wheel.
    // Limit frequency for the actual game frame rate.
    const float Hz=FMath::Min3(6.f+.35f*Input.Speed,14.f,.36f/Dt);
    const float Advance=2.f*PI*Hz*Dt;
    Phase=FMath::Fmod(Phase+Advance,2.f*PI);
    GrainPhase=FMath::Fmod(GrainPhase+.63f*Advance,2.f*PI);
    const float Rumble=FMath::Min(Rough,1.6f)*(.18f*FMath::Sin(Phase)+.09f*FMath::Sin(GrainPhase));
    // Steering's slow ramp would suppress most of a short road impulse.
    RoadOutput=FMath::FInterpConstantTo(RoadOutput,FMath::Clamp(Impact+Groove+Rumble,-.65f,.65f),Dt,22.f);
    return RoadOutput;
}

float FWheelForce::Update(const FWheelForceInput& Input, float Turn, float Dt, int32 Percent, FWheelFeel Feel)
{
    if (Percent<=0 || !Feel.Valid() || !(Dt>0 && Dt<.12f) || !FMath::IsFinite(Turn) ||
        !FMath::IsFinite(Input.Speed) || !FMath::IsFinite(Input.Load) ||
        !FMath::IsFinite(Input.Slip) || !FMath::IsFinite(Input.Loose) ||
        !FMath::IsFinite(Input.FrontUse) || !FMath::IsFinite(Input.RearSlip) ||
        Input.Speed<=.4f || Input.Load<=0) {
        *this={};
        return 0;
    }
    for (const auto& Tire : Input.Tires) {
        if (!FMath::IsFinite(Tire.Travel) || !FMath::IsFinite(Tire.Roughness) ||
            !FMath::IsFinite(Tire.RutMm) || !FMath::IsFinite(Tire.StrokeM)) {
            *this={};
            return 0;
        }
    }

    // Preserve the original 0-50% response. Above 50%, add weight early
    // in a turn without adding a step at center or saturating at part lock.
    const int32 Strength=FMath::Min(Percent,MaxPercent);
    const float Extra=FMath::Max(0.f,(Strength-50)/50.f);
    const float Steering=Turn*(1.f+3.f*Extra)/(1.f+3.f*Extra*FMath::Abs(Turn));

    // Apply grip after shaping so the wheel still lightens on understeer.
    const float Rolling=FMath::Clamp((Input.Speed-.4f)/4.f,0.f,1.f);
    const float Base=Steering*(.4f+.6f*FMath::Min(Input.Speed/22.f,1.f));
    const float Gain=Feel.Weight*.01f;
    const float Weighted=Base*Gain/(1.f+(Gain-1.f)*FMath::Abs(Base));
    // Combined demand can reach the limit well before the 8 degree
    // lateral curve peak. Require slip so straight braking stays quiet.
    const float Saturated=FMath::SmoothStep(.76f,1.f,Input.FrontUse)*FMath::SmoothStep(.8f,4.f,Input.Slip);
    const float Slide=FMath::SmoothStep(2.f,10.f,Input.Slip);
    const float DesiredGrip=1.f-.76f*FMath::Max(.65f*Saturated,Slide);
    Grip=Ready ? FMath::Lerp(Grip,DesiredGrip,1.f-FMath::Exp(-Dt/.055f)) : DesiredGrip;
    const float Align=-Weighted*Grip*(1.f-.35f*Input.Loose);
    const float Rear=FMath::Abs(Input.RearSlip);
    const float Excess=FMath::SmoothStep(1.f,8.f,Rear-Input.Slip);
    const float Cue=.16f*FMath::Sign(Input.RearSlip)*Excess*FMath::SmoothStep(3.f,11.f,Rear)
        *FMath::SmoothStep(3.f,9.f,Input.Speed);
    Counter=FMath::Lerp(Counter,Cue,1.f-FMath::Exp(-Dt/.075f));
    const float Damping=Ready ? FMath::Clamp((PreviousTurn-Turn)*(.045f*(1.f+Extra)*FMath::Sqrt(Gain))/Dt,-.16f,.16f) : 0.f;
    Road=RoadForce(Input,Dt)*Rolling*(Feel.Road*.01f);
    PreviousTurn=Turn;
    Ready=true;
    const float Target=Rolling*FMath::Min(Input.Load,1.2f)*(Align+Damping+Counter);

    // Limit the rise rate and drop any residual push across center.
    if (Target*Output<0) Output=0;
    Output=FMath::FInterpConstantTo(Output,FMath::Clamp(Target,-1.f,1.f),Dt,4.f);
    return FMath::Clamp(Output+Road,-1.f,1.f)*(Strength*.01f);
}

void FWheelForce::AppendTelemetry(FString& Out,const FWheelForceInput& Input,float Turn,int32 Percent,float Command) const
{
    float Rut=0.f;
    for(const auto& Tire:Input.Tires) Rut=FMath::Max(Rut,FMath::Abs(Tire.RutMm));
    Out.Appendf(TEXT(",%.4f,%.4f,%.3f,%.4f,%.4f,%.3f,%.4f,%.4f,%.4f,%d,%.5f"),
        Turn,Input.FrontUse,Input.RearSlip,Grip,Counter,Rut,Groove,Impact,Road,Percent,Command);
}
