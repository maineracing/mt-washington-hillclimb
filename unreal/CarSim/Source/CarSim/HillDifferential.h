#pragma once

#include <algorithm>

// Positive drive in wheel-side torque units. Each coupling can recover only
// demand that the source tire(s) would otherwise have to discard.
namespace HillDifferential
{
    struct FAxle
    {
        float Left, Right;

        float Total() const { return Left+Right; }

        // Bias an equal split only when a wheel cannot accept its half.
        // The final per-tire cut still applies if the other tire is saturated.
        FAxle Deliver(float Demand, float TransferLimit) const
        {
            const float Half=.5f*Demand;
            const float Shift=std::clamp(std::max(0.f,Half-Left)-std::max(0.f,Half-Right),
                -TransferLimit,TransferLimit);
            return {std::min(Left,Half-Shift),std::min(Right,Half+Shift)};
        }

        // Return rejected torque to the tires that could not take their
        // share. Preserve any torque already accepted by the other side.
        void Restore(float Demand, float Fraction)
        {
            const float Unused=std::max(0.f,Demand-Total());
            const float ToLeft=std::clamp(.5f*Demand-Left,0.f,Unused);
            Left+=Fraction*ToLeft;
            Right+=Fraction*(Unused-ToLeft);
        }
    };

    struct FDrive
    {
        FAxle Front, Rear;
    };

    inline FDrive Allocate(FDrive Capacity, float Front, float Rear, float FrontLock, float RearLock, float CenterLock,
        float TractionCut=1.f)
    {
        FDrive Out{Capacity.Front.Deliver(Front,FrontLock),Capacity.Rear.Deliver(Rear,RearLock)};
        const float UnusedFront=std::max(0.f,Front-Out.Front.Total());
        const float UnusedRear=std::max(0.f,Rear-Out.Rear.Total());
        // A positive balance is rejected front torque available at the rear.
        // Re-evaluate the receiving axle once, with the same side-to-side limit.
        const float Balance=std::clamp(UnusedFront-UnusedRear,-CenterLock,CenterLock);
        float Transfer=0.f;
        if (Balance>0.f) {
            const float Before=Out.Rear.Total();
            Out.Rear=Capacity.Rear.Deliver(Rear+Balance,RearLock);
            Transfer=Out.Rear.Total()-Before;
        } else if (Balance<0.f) {
            const float Before=Out.Front.Total();
            Out.Front=Capacity.Front.Deliver(Front-Balance,FrontLock);
            Transfer=Before-Out.Front.Total();
        }
        // Only the actual center transfer changes the axle requests. With
        // TC off they must still sum to the full gearbox output.
        if (TractionCut<1.f) {
            Out.Front.Restore(Front-Transfer,1.f-TractionCut);
            Out.Rear.Restore(Rear+Transfer,1.f-TractionCut);
        }
        return Out;
    }
}
