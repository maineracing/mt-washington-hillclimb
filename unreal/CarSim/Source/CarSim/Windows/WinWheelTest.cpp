#include "WinWheel.h"
#include "WinWheelDevices.h"
#include "../CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Dom/JsonObject.h"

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
        if (!Commit(true)) return Fail(TEXT("Cannot save profile"));
        Close();
        if (!Enabled || Saved.Buttons[0]!=6 || Saved.Buttons[1]!=7 || Saved.LockPercent!=95 ||
            Saved.Gas.Axis!=3 || Saved.Brake.Axis!=2) return Fail(TEXT("Profile reload"));
        FWheelProfile Other=Saved;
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
    if (Seconds>=5.9f && Seconds<6.f) {
        Report.SetNumberField(TEXT("speed_m_s"),Speed);
        Report.SetNumberField(TEXT("yaw_deg"),FMath::Abs(Car.GetActorRotation().Yaw));
    }
    if (Seconds<10.f) return false;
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
