#include "WinWheel.h"
#include "WinWheelDevices.h"
#include "../CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    bool CheckTorque()
    {
        constexpr float Dt=1.f/60.f;
        FFrontAxle Road{24,1,0,0,0};
        auto Steady=[&](float Turn, int32 Strength=25) {
            FWheelForce Model;
            float Torque=0;
            for (int I=0; I<60; ++I) Torque=Model.Update(Road,Turn,1.f/60.f,Strength);
            return Torque;
        };
        const float Left=Steady(-.6f);
        if (Left<=0 || !FMath::IsNearlyEqual(Left,-Steady(.6f)) || Steady(0)!=0 ||
            Steady(-1,0)!=0 || !FMath::IsNearlyEqual(Steady(-.1f,50),.05f) ||
            !FMath::IsNearlyEqual(Steady(-1,100),1.f) || Steady(-1,150)>1.f) return false;
        float Previous=0;
        for (int32 Strength=5; Strength<=100; Strength+=5) {
            const float SmallTurn=Steady(-.1f,Strength);
            if (SmallTurn<=Previous || SmallTurn>=Steady(-.5f,Strength) ||
                Steady(-.5f,Strength)>=Steady(-1,Strength) || Steady(-1,Strength)>Strength*.01f ||
                !FMath::IsNearlyEqual(SmallTurn,-Steady(.1f,Strength)) || Steady(0,Strength)!=0) return false;
            Previous=SmallTurn;
        }
        if (Steady(-.1f,65)<2.f*Steady(-.1f,50)) return false;
        const float Strong=Steady(-.6f,100);
        Road.Slip=16;
        if (Steady(-.6f)>=Left*.4f || Steady(-.6f,100)>=Strong*.4f) return false;
        Road.Slip=0;
        Road.Speed=3;
        if (Steady(-.6f)>=Left) return false;
        Road.Speed=24;
        FWheelForce Model;
        if (Model.Update(Road,-1,Dt,100)>4.f*Dt || Model.Update(Road,-1,Dt,0)!=0) return false;
        if (Model.Update(Road,-1,Dt,25)>=Left) return false;
        Road.Load=0;
        if (Model.Update(Road,-1,Dt,25)!=0) return false;
        Road.Load=1;
        Road.Loose=1;
        if (Model.Update(Road,0,Dt,25)==0) return false;
        Road.Loose=0;
        Road.Travel=.3f;
        if (Model.Update(Road,0,Dt,25)<=0 || Model.Update(Road,.9f,.2f,25)!=0) return false;
        Road.Speed=0;
        return Model.Update(Road,1,Dt,25)==0;
    }

    bool CheckOldProfile(const FString& Path)
    {
        FString Json;
        TSharedPtr<FJsonObject> Data;
        if (!FFileHelper::LoadFileToString(Json,*Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Data) || !Data) return false;
        Data->RemoveField(TEXT("forcePercent"));
        Data->RemoveField(TEXT("invertForce"));
        Json.Reset();
        FWheelProfile Old;
        return FJsonSerializer::Serialize(Data.ToSharedRef(),TJsonWriterFactory<>::Create(&Json)) &&
            FFileHelper::SaveStringToFile(Json,*Path) && Old.Load(Path,false) &&
            Old.ForcePercent==0 && !Old.InvertForce && Old.LockPercent==95;
    }
}

// Exercise the production calibration, profile and driving paths without a
// USB device. The reader itself must still be checked with a physical wheel.
bool FWinWheel::Test(ACarPawn& Car, float Seconds, FJsonObject& Report)
{
    auto Fail=[&](const TCHAR* Why) {
        Report.SetStringField(TEXT("error"),Why);
        return true;
    };
    FWheelSample R;
    // G920-style centered X and inverted brake (Z), throttle (Rx), clutch.
    R.Wheel[0]=.49f;
    R.Wheel[2]=R.Wheel[3]=R.Wheel[4]=1.f;
    auto Send=[&](bool Human=true, bool Available=true) {
        FMemory::Memcpy(R.Pedals,R.Wheel,sizeof(R.Wheel));
        Process(Car,Human,Available,R);
    };
    if (!TestStarted) {
        if (!Devices->Enumerate()) return Fail(TEXT("DirectInput enumeration"));
        Report.SetNumberField(TEXT("attached_game_controllers"),Devices->List.Num());
        Report.SetBoolField(TEXT("simulated_wheel_samples"),true);
        Car.DrivePad();
        WheelId=TEXT("000000000000000000000000C262046D");
        Panel=true;
        Send(false);
        Click(Car,TEXT("Start"));
        if (!Capture() || Capture()) return Fail(TEXT("Missing steering travel accepted"));
        R.Wheel[0]=0;
        Send(false);
        if (!Capture() || Capture()) return Fail(TEXT("Same-side lock accepted"));
        R.Wheel[0]=1;
        Send(false);
        if (!Capture()) return Fail(TEXT("Right lock"));
        R.Wheel[0]=.49f;
        R.Wheel[3]=0;
        Send(false);
        if (!Capture() || Capture()) return Fail(TEXT("Combined pedals accepted"));
        R.Wheel[2]=.18f;
        Send(false);
        if (Capture()) return Fail(TEXT("Ambiguous pedal capture"));
        R.Wheel[3]=1;
        Send(false);
        if (!Capture()) return Fail(TEXT("Brake capture"));
        R.Wheel[2]=1;
        R.Wheel[4]=0;
        Send(false);
        if (!Capture() || Draft.Clutch.Pedal(Sample,.03f)<.99f) return Fail(TEXT("Clutch capture"));
        R.Wheel[4]=1;
        Click(Car,TEXT("Bind0"));
        R.Buttons[6]=true;
        Send(false);
        R.Buttons[6]=false;
        Click(Car,TEXT("Bind1"));
        R.Buttons[7]=true;
        Send(false);
        R.Buttons[7]=false;
        Click(Car,TEXT("LockMinus"));
        if (Draft.ForcePercent || !CheckTorque()) return Fail(TEXT("Force model"));
        Devices->List.Add({WheelId,TEXT("Simulated G920"),true,true});
        for (int32 I=0; I<21; ++I) Click(Car,TEXT("ForcePlus"));
        FWheelProfile Maximum;
        if (Draft.ForcePercent!=100 || !Commit(true) || !Maximum.Load(ProfilePath(),false) ||
            Maximum.ForcePercent!=100) return Fail(TEXT("Maximum strength or reload"));
        for (int32 I=0; I<7; ++I) Click(Car,TEXT("ForceMinus"));
        Click(Car,TEXT("Invert"));
        if (!Commit(true)) return Fail(TEXT("Cannot save profile"));
        Close();
        if (!Enabled || Saved.Buttons[0]!=6 || Saved.Buttons[1]!=7 || Saved.LockPercent!=95 ||
            Saved.Gas.Axis!=3 || Saved.Brake.Axis!=2) return Fail(TEXT("Profile reload"));
        FWheelProfile Other=Saved;
        if (Saved.ForcePercent!=65 || !Saved.InvertForce || Saved.MotorForce(.25f)!=-.25f ||
            !CheckOldProfile(ProfilePath())) return Fail(TEXT("Feedback settings or legacy profile"));
        Other.InvertForce=false;
        if (Other.MotorForce(.25f)!=.25f) return Fail(TEXT("Normal torque direction"));
        Other.ForcePercent=101;
        if (Other.Valid(false)) return Fail(TEXT("Invalid feedback strength"));
        Other.ForcePercent=0;
        Report.SetBoolField(TEXT("force_model_and_legacy_profile"),true);
        Other.Gas={0,0,1};
        if (Other.Valid(false) || !Other.Valid(true)) return Fail(TEXT("Separate USB pedal mapping"));
        FWheelSample Standalone;
        Standalone.Pedals[0]=.5f;
        if (!FMath::IsNearlyEqual(Other.Gas.Pedal(Standalone,0),.5f)) return Fail(TEXT("Non-inverted pedal"));
        Other.Brake.Axis=12;
        if (Other.Valid(true)) return Fail(TEXT("Corrupt axis"));
        Report.SetBoolField(TEXT("calibration_and_reload"),true);
        R.Wheel[0]=.495f;
        R.Wheel[3]=.99f;
        Send();
        if (Car.Steering!=0 || Car.Throttle!=0 || !Driving) return Fail(TEXT("Deadzone"));
        R.Wheel[0]=0;
        R.Wheel[2]=.18f;
        Send();
        if (Car.Steering>-.99f || Car.Brake<.99f || Car.bReverse) return Fail(TEXT("Brake at rest or left lock"));
        R.Wheel[0]=1;
        R.Wheel[3]=0;
        Send();
        if (Car.Steering<.99f || Car.Brake<.99f || Car.Throttle<.99f) return Fail(TEXT("Independent pedals"));
        {
            TGuardValue<bool> AllowInput(Car.bTestMode,false);
            Car.SteeringInput(0);
            Car.ThrottleInput(0);
            Car.BrakeInput(0);
            if (Car.Steering<.99f || Car.Brake<.99f || Car.Throttle<.99f) return Fail(TEXT("Idle gamepad overwrote wheel"));
        }
        Send(true,false);
        if (Driving || Car.Steering!=0 || Car.Throttle!=0 || Car.Brake!=0) return Fail(TEXT("Disconnect"));
        Send();
        if (Car.Throttle!=0) return Fail(TEXT("Throttle armed on reconnect"));
        R.Wheel[0]=.49f;
        R.Wheel[3]=R.Wheel[2]=1;
        Send();
        if (!Armed) return Fail(TEXT("Throttle did not rearm"));
        Report.SetBoolField(TEXT("independent_pedals_and_disconnect"),true);
        TestStarted=true;
    }
    if (Seconds>1.f && Seconds<6.f) {
        R.Wheel[3]=.34f;
        if (Seconds>4.f) R.Wheel[0]=.67f;
    }
    if (Seconds>=6.f) R.Wheel[2]=.18f;
    Send();
    const float Speed=FMath::Abs(Car.Movement()->GetForwardSpeed())*.01f;
    // Run real pad telemetry through the model, never the motor.
    const auto Front=FFrontAxle::Read(Car);
    const float Steering=Saved.Turn(Sample);
    const float Baseline=TestBaseline.Update(Front,Steering,1.f/60.f,50);
    const float Torque=Feedback.Update(Front,Steering,1.f/60.f,Saved.ForcePercent);
    if (!FMath::IsFinite(Torque) || FMath::Abs(Torque)>.65001f || Devices->ForceReady())
        return Fail(TEXT("Feedback limit or physical motor opened during test"));
    if (Seconds>=5.9f && Seconds<6.f) {
        Report.SetNumberField(TEXT("pad_force_at_50"),Baseline);
        Report.SetNumberField(TEXT("pad_restoring_force"),Torque);
        Report.SetNumberField(TEXT("force_percent"),Saved.ForcePercent);
        if (!(Baseline<-.001f && Torque<1.4f*Baseline)) return Fail(TEXT("Weak pad feedback at 65%"));
        Report.SetNumberField(TEXT("speed_m_s"),Speed);
        Report.SetNumberField(TEXT("yaw_deg"),FMath::Abs(Car.GetActorRotation().Yaw));
    }
    if (Seconds<10.f) return false;
    if (!Report.HasField(TEXT("pad_restoring_force")) || Torque!=0)
        return Fail(TEXT("Missing pad feedback or torque at rest"));
    double Moving=0, Turn=0;
    Report.SetNumberField(TEXT("stop_m_s"),Speed);
    if (!Report.TryGetNumberField(TEXT("speed_m_s"),Moving) || Moving<4 ||
        !Report.TryGetNumberField(TEXT("yaw_deg"),Turn) || Turn<4 || Speed>1 || Car.bReverse)
        return Fail(TEXT("Test pad acceleration, steering or stop"));
    if (!Commit(false)) return Fail(TEXT("Disable"));
    Send();
    if (Driving || Car.Movement()->SteeringInputRate.InputCurveFunction!=EInputFunctionType::SquaredFunction)
        return Fail(TEXT("Input fallback"));
    return true;
}
