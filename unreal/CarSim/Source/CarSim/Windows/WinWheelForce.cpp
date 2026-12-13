#include "WinWheelForce.h"
#include "../CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

FFrontAxle FFrontAxle::Read(const ACarPawn& Car)
{
    FFrontAxle Front;
    const auto* Movement=Car.Movement();
    Front.Speed=FMath::Abs(Movement->GetForwardSpeed())*.01f;
    static const FName Gravel(TEXT("PM_LooseGravel")), Dirt(TEXT("PM_OffRoad"));
    for (int32 I=0; I<2; ++I) {
        const auto Corner=Car.ReadCorner(I);
        if (!Corner.Valid || !Corner.InContact) continue;
        Front.Load+=Corner.LoadN;
        Front.Slip+=Corner.SlipDeg*Corner.LoadN;
        Front.Travel+=(I==0 ? -1.f : 1.f)*Corner.TravelUsed;
        const auto* Surface=Movement->GetWheelState(I).PhysMaterial.Get();
        if (Surface && (Surface->GetFName()==Gravel || Surface->GetFName()==Dirt))
            Front.Loose+=Corner.LoadN;
    }
    if (Front.Load>0) {
        Front.Slip/=Front.Load;
        Front.Loose/=Front.Load;
        Front.Load/=(4.903325f*Car.VehicleMassKg);
    }
    return Front;
}

float FWheelForce::Update(const FFrontAxle& Front, float Turn, float Dt, int32 Percent)
{
    if (Percent<=0 || !(Dt>0 && Dt<.12f) || !FMath::IsFinite(Turn) ||
        !FMath::IsFinite(Front.Speed) || !FMath::IsFinite(Front.Load) ||
        !FMath::IsFinite(Front.Slip) || !FMath::IsFinite(Front.Loose) ||
        !FMath::IsFinite(Front.Travel) || Front.Speed<=.4f || Front.Load<=0) {
        *this={};
        return 0;
    }

    // Approximate aligning torque. The front tires lighten past peak grip.
    const float Rolling=FMath::Clamp((Front.Speed-.4f)/4.f,0.f,1.f);
    const float Weight=.4f+.6f*FMath::Min(Front.Speed/22.f,1.f);
    const float Grip=1.f-.72f*FMath::Clamp((Front.Slip-4.f)/10.f,0.f,1.f);
    const float Align=-Turn*Weight*Grip*(1.f-.35f*Front.Loose);
    const float Damping=Ready ? FMath::Clamp((PreviousTurn-Turn)*.045f/Dt,-.16f,.16f) : 0.f;
    const float Bump=Ready ? FMath::Clamp((Front.Travel-PreviousTravel)*.018f/Dt,-.10f,.10f) : 0.f;
    PreviousTurn=Turn;
    PreviousTravel=Front.Travel;
    Ready=true;
    Phase=FMath::Fmod(Phase+2.f*PI*Dt*FMath::Min(5.f+.55f*Front.Speed,17.f),2.f*PI);
    const float Texture=.06f*Front.Loose*FMath::Sin(Phase);
    const float Target=Rolling*FMath::Min(Front.Load,1.2f)*(Align+Damping+Bump+Texture);

    // Limit the rise rate and drop any residual push across center.
    if (Target*Output<0) Output=0;
    Output=FMath::FInterpConstantTo(Output,FMath::Clamp(Target,-1.f,1.f),Dt,4.f);
    return Output*(FMath::Min(Percent,MaxPercent)*.01f);
}
