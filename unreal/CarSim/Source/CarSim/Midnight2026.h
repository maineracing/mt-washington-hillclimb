#pragma once

#include "CoreMinimal.h"
#include "RoadCars.h"

// The Hill Climb Car uses estimated torque curves and aerodynamic coefficients.
// Keep the estimates together and separate from the lab's setup parameters.
namespace Midnight2026
{
    constexpr float TorqueNm = 922.f;
    constexpr float Redline = 9500.f;
    constexpr float FinalDrive = 4.44f;
    // Estimates for dry pavement. Freeze the active settings when Chaos is built.
    struct FHandling
    {
        ERoadCar Model=ERoadCar::Midnight;
        float StaticFrontN=3185.f, StaticRearN=2307.f;

        void SelectCar(ERoadCar Car, float MassKg, float FrontFraction)
        {
            Model=Car;
            if (Car==ERoadCar::Midnight) return;
            const bool Stock=Car==ERoadCar::Street;
            StaticFrontN=MassKg*4.903325f*FrontFraction;
            StaticRearN=MassKg*4.903325f*(1.f-FrontFraction);
            RoadShifts=false; // use each gearbox's own automatic thresholds
            DragArea=Stock ? .78f : .92f;
            LiftArea=Stock ? 0.f : .45f;
            FrontBrakeGain=RollingDriveGain=0.f;
            FrontLockNm=Stock ? 0.f : 65.f;
            RearLockNm=Stock ? 0.f : 95.f;
            CenterLockNm=Stock ? 75.f : 100.f;
            GripScale=Stock ? 1.f : 1.06f;
            BarRate=Stock ? 2300.f : 1400.f;
            CornerLoadRelief=0.f;
            RearSlowSlope=.05f;
        }

        float FrontBrakeGain = .45f;
        float BiasStart = .06f;
        float BiasFull = .31f;
        bool RoadShifts = true;
        bool Response = true;
        static constexpr float FirstDownRPM = 4450.f;
        static constexpr float PedalMid = .56f;
        // Estimated active coupling limits, expressed at the wheels.
        float FrontLockNm = 130.f;
        float RearLockNm = 250.f;
        float CenterLockNm = 120.f;
        static constexpr float CouplingSeconds = .085f;
        bool Footprint = true;
        float BarRate = 1100.f; // N/m of differential front wheel travel
        float Proportion = .70f;
        bool Compliant = true;
        // Additional extension under light load, then the main spring rate.
        static constexpr float TenderCm = 2.5f;
        static constexpr float TransitionCm = 1.6f; // above the original full droop
        static constexpr float KneeMS = .12f;
        static constexpr float BumpSlope = .12f;
        static constexpr float ExtensionSlope = .26f;
        static constexpr float RearRateScale = .96f;
        float GripScale = 1.10f;
        float LoadExponent = .10f;
        float DragArea = 1.06f; // Cd A, m²
        float LiftArea = 3.20f; // magnitude of Cl A, m²
        float FrontAero = .47f;
        float LoadSlope = .10f;
        float CornerLoadRelief = .08f;
        float RearSlowSlope = .10f;
        float RollingDriveGain = .16f;

        static FHandling ForTest()
        {
            FHandling H;
            if (FParse::Param(FCommandLine::Get(),TEXT("HillBaseBrakes"))) H.FrontBrakeGain=0.f;
            if (FParse::Param(FCommandLine::Get(),TEXT("HillBaseSectors")) ||
                FParse::Param(FCommandLine::Get(),TEXT("HillBaseTrail"))) {
                H.BiasStart=.25f;
                H.BiasFull=.60f;
            }
            H.RoadShifts=!FParse::Param(FCommandLine::Get(),TEXT("HillBaseShifts"));
            H.Response=!FParse::Param(FCommandLine::Get(),TEXT("HillBaseResponse"));
            if (FParse::Param(FCommandLine::Get(),TEXT("HillAxleDrive"))) H.CenterLockNm=0.f;
            if (FParse::Param(FCommandLine::Get(),TEXT("HillBaseDrive")))
                H.FrontLockNm=H.RearLockNm=H.CenterLockNm=0.f;
            H.Footprint=!FParse::Param(FCommandLine::Get(),TEXT("HillBaseEntry"));
            if (!H.Footprint || FParse::Param(FCommandLine::Get(),TEXT("HillSurfaceOnly")))
                H.BarRate=H.Proportion=0.f;
            H.Compliant=!FParse::Param(FCommandLine::Get(),TEXT("HillBaseRide"));
            if (FParse::Param(FCommandLine::Get(),TEXT("HillNoFrontBar"))) H.BarRate=0.f;
            const bool BaseFast=FParse::Param(FCommandLine::Get(),TEXT("HillBaseFast"));
            // Keep historical comparisons on the tire and drive limits they used.
            const bool BaseHairpin=BaseFast || FParse::Param(FCommandLine::Get(),TEXT("HillBaseRotation")) ||
                FParse::Param(FCommandLine::Get(),TEXT("HillBaseHairpin"));
            if (BaseHairpin || FParse::Param(FCommandLine::Get(),TEXT("HillBaseTires")))
                H.CornerLoadRelief=H.RearSlowSlope=0.f;
            if (BaseHairpin || FParse::Param(FCommandLine::Get(),TEXT("HillBaseSecond")))
                H.RollingDriveGain=0.f;
            if (BaseFast || FParse::Param(FCommandLine::Get(),TEXT("HillBaseBalance")))
                H.FrontAero=.49f;
            if (BaseFast || FParse::Param(FCommandLine::Get(),TEXT("HillBaseLateral")))
                H.LoadSlope=0.f;
            if (FParse::Param(FCommandLine::Get(),TEXT("HillBaseTires"))) {
                H.LoadSlope=0.f;
                H.GripScale=1.f;
                H.LoadExponent=0.f;
            }
            if (FParse::Param(FCommandLine::Get(),TEXT("HillBaseAero"))) {
                H.DragArea=1.02f;
                H.LiftArea=2.6f;
                H.FrontAero=.46f;
            }
            return H;
        }

        float LoadRatio(float LoadN, bool Front) const
        {
            return LoadN/(Front ? StaticFrontN : StaticRearN);
        }

        // Increase lateral demand at a given slip angle on the loaded outside
        // tire. Saturate at twice static load and keep the combined grip cap.
        float LateralResponse(float LoadN, bool Front, float Slow) const
        {
            const float Loaded=FMath::Clamp(LoadRatio(LoadN,Front)-1.f,0.f,1.f);
            return 1.f+LoadSlope*Loaded+(Front ? 0.f : Slow*Loaded*RearSlowSlope);
        }

        // The force budget still vanishes at zero load. Reference loads
        // reflect the baseline static front and rear corners, in newtons.
        float Grip(float LoadN, bool Front, float Corner) const
        {
            if (LoadExponent==0.f) return 1.f;
            const float Ratio=FMath::Clamp(LoadRatio(LoadN,Front),.55f,2.5f);
            // Reduce load sensitivity only above static load. Even at full
            // transfer the coefficient still falls with increasing load.
            const float Relief=Ratio>1.f ? CornerLoadRelief*Corner : 0.f;
            return GripScale*FMath::Pow(Ratio,Relief-LoadExponent);
        }
    };

    inline float Density(float HeightM)
    {
        return 1.225f * FMath::Pow(1.f - .0000225577f * FMath::Clamp(HeightM,0.f,3000.f), 4.25588f);
    }

    inline float TorqueScale(float HeightM)
    {
        // Assume boost can compensate up to 1 km, then partially derate.
        return 1.f - .5f * (1.f - Density(FMath::Max(1000.f,HeightM)) / Density(1000.f));
    }

    inline float DynamicPressure(float HeightM, float SpeedMS)
    {
        return .5f * Density(HeightM) * FMath::Square(SpeedMS);
    }
}
