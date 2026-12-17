#include "WinWheel.h"
#include "WinWheelDevices.h"
#include "../CarLab.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include <limits>

namespace
{
    bool CheckTorque()
    {
        constexpr float Dt=1.f/60.f;
        FWheelForceInput Road{24,1};
        auto Steady=[&](float Turn, int32 Strength=25, FWheelFeel Feel={}) {
            FWheelForce Model;
            float Torque=0;
            for (int I=0; I<60; ++I) Torque=Model.Update(Road,Turn,1.f/60.f,Strength,Feel);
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
        if (Steady(-.1f,100,{200,60})<1.4f*Steady(-.1f,100) || Steady(0,100,{200,60})!=0)
            return false;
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
        if (Model.Update(Road,.9f,.2f,25)!=0) return false;
        Road.Speed=0;
        return Model.Update(Road,1,Dt,25)==0;
    }

    bool CheckCornerCues(FJsonObject& Report)
    {
        for(const float Dt : {1.f/30,1.f/60,1.f/120}) {
            FWheelForceInput Input{20,1};
            for(auto& Tire:Input.Tires) Tire={true,0,.4f};
            auto Steady=[&](float Front,float Use,float Rear,float Turn) {
                Input.Slip=Front; Input.FrontUse=Use; Input.RearSlip=Rear;
                FWheelForce Wheel;
                float Value=0;
                for(int32 I=0;I*Dt<1.f;++I) Value=Wheel.Update(Input,Turn,Dt,50);
                return Value;
            };
            const float Normal=Steady(3.f,.6f,0.f,-.4f);
            const float Loaded=Steady(3.f,1.f,0.f,-.4f);
            const float Sliding=Steady(10.f,1.f,0.f,-.4f);
            if(!(Normal>Loaded && Loaded>Sliding && Sliding>0 && Loaded<.8f*Normal))return false;
            const float Partial=Steady(2.f,.7f,6.f,0);
            const float Full=Steady(2.f,.7f,12.f,0);
            if(!(Partial>0 && Full>Partial && Full<=.08001f) ||
                !FMath::IsNearlyEqual(Full,-Steady(2.f,.7f,-12.f,0)) ||
                Steady(9.f,1.f,9.f,0)!=0 || Steady(0,1,0,0)!=0)return false;
            FWheelForce Model,Muted;
            Model.Update(Input,0,Dt,50);
            Muted.Update(Input,0,Dt,50,{100,0});
            Input.Tires[1].RutMm=20;
            const float Crossing=Model.Update(Input,0,Dt,50);
            if(!FMath::IsNearlyEqual(Crossing,.054f,.0001f) || Muted.Update(Input,0,Dt,50,{100,0})!=0)return false;
            for(int32 I=0;I*Dt<.5f;++I)Model.Update(Input,0,Dt,50);
            if(FMath::Abs(Model.Groove)>.001f)return false;
            Input.Tires[1].RutMm=0;
            if(Model.Update(Input,0,Dt,50)>=-.02f)return false;
            auto Shock=[&](float Velocity){
                FWheelForce Wheel;
                auto Bump=Input;
                Wheel.Update(Bump,0,Dt,50);
                Bump.Tires[1].Travel+=Velocity*Dt/Bump.Tires[1].StrokeM;
                return Wheel.Update(Bump,0,Dt,50);
            };
            if(Shock(.1f)!=0 || !(Shock(1.f)>Shock(.5f) && Shock(.5f)>0))return false;
            Input.RearSlip=std::numeric_limits<float>::quiet_NaN();
            if(Model.Update(Input,.5f,Dt,50)!=0 || Model.Groove!=0 || Model.Counter!=0)return false;
            Report.SetNumberField(TEXT("steering_normal_50"),Normal);
            Report.SetNumberField(TEXT("steering_saturated_50"),Loaded);
            Report.SetNumberField(TEXT("steering_sliding_50"),Sliding);
            Report.SetNumberField(TEXT("rear_slide_partial_50"),Partial);
            Report.SetNumberField(TEXT("rear_slide_full_50"),Full);
            Report.SetNumberField(TEXT("rut_crossing_50"),Crossing);
        }
        return true;
    }

    bool CheckRoadFeel()
    {
        for (const float Dt : {1.f/30,1.f/60,1.f/120}) {
            FWheelForceInput Flat{15,1};
            for (auto& Tire : Flat.Tires) Tire={true,0,.4f};
            for (int32 I=0; I<4; ++I) {
                FWheelForce Model, Muted;
                if (Model.Update(Flat,0,Dt,100)!=0) return false;
                Muted.Update(Flat,0,Dt,100,{100,0});
                auto Shoulder=Flat;
                Shoulder.Tires[I].Roughness=1;
                const float Side=I%2 ? 1.f : -1.f;
                float First=0, Return=0, Vibration=0;
                for (int32 Frame=0; Frame*Dt<1.f; ++Frame) {
                    const float Torque=Model.Update(Shoulder,0,Dt,100);
                    if (Frame*Dt<.05f) First=FMath::Max(First,Side*Torque);
                    if (Frame*Dt>.25f) Vibration=FMath::Max(Vibration,FMath::Abs(Torque));
                    if (Muted.Update(Shoulder,0,Dt,100,{100,0})!=0) return false;
                }
                for (int32 Frame=0; Frame*Dt<.3f; ++Frame) {
                    const float Torque=Model.Update(Flat,0,Dt,100);
                    if (Frame*Dt<.05f) Return=FMath::Max(Return,-Side*Torque);
                    if (Frame*Dt>.2f && Torque!=0) return false;
                }
                if (First<.08f || Return<.08f || Vibration<.04f) return false;
            }
            FWheelForce Paired;
            Paired.Update(Flat,0,Dt,100);
            Flat.Tires[0].Travel=Flat.Tires[1].Travel=.8f;
            if (FMath::Abs(Paired.Update(Flat,0,Dt,100))<.04f) return false;
            for (auto& Tire : Flat.Tires) Tire.Roughness=1;
            for (int32 I=0; I<100; ++I) {
                const float Force=Paired.Update(Flat,1,Dt,35,{200,100});
                if (!FMath::IsFinite(Force) || FMath::Abs(Force)>.35001f) return false;
            }
            if (Paired.Update(Flat,1,Dt,0)!=0) return false;
        }
        return true;
    }

    bool CheckOldProfile(const FString& Path)
    {
        FString Json;
        TSharedPtr<FJsonObject> Data;
        if (!FFileHelper::LoadFileToString(Json,*Path) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Data) || !Data) return false;
        Data->RemoveField(TEXT("weightPercent"));
        Data->RemoveField(TEXT("roadPercent"));
        Data->RemoveField(TEXT("button6"));
        FWheelProfile Previous;
        Json.Reset();
        if (!FJsonSerializer::Serialize(Data.ToSharedRef(),TJsonWriterFactory<>::Create(&Json)) ||
            !FFileHelper::SaveStringToFile(Json,*Path) || !Previous.Load(Path,false) ||
            Previous.Buttons[FWheelProfile::Handbrake]!=-1 || Previous.ForcePercent!=65 || Previous.Feel.Weight!=100 || Previous.Feel.Road!=60) return false;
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
    if (TestStarted && !Enabled) return TestShoulder(Car,Seconds-10.f,Report);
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
        Click(Car,TEXT("Bind6"));
        R.Buttons[8]=true;
        Send(false);
        R.Buttons[8]=false;
        Click(Car,TEXT("LockMinus"));
        if (Draft.ForcePercent || !CheckTorque()) return Fail(TEXT("Force model"));
        if (!CheckRoadFeel()) return Fail(TEXT("Road feel or individual wheel response"));
        if (!CheckCornerCues(Report)) return Fail(TEXT("Cornering, groove or suspension feedback"));
        Report.SetBoolField(TEXT("corner_cues_30_60_120_hz"),true);
        Report.SetBoolField(TEXT("four_tire_road_feedback"),true);
        Devices->List.Add({WheelId,TEXT("Simulated G920"),true,true});
        for (int32 I=0; I<21; ++I) Click(Car,TEXT("ForcePlus"));
        FWheelProfile Maximum;
        if (Draft.ForcePercent!=100 || !Commit(true) || !Maximum.Load(ProfilePath(),false) ||
            Maximum.ForcePercent!=100) return Fail(TEXT("Maximum strength or reload"));
        for (int32 I=0; I<7; ++I) Click(Car,TEXT("ForceMinus"));
        Click(Car,TEXT("WeightPlus"));
        Click(Car,TEXT("WeightPlus"));
        Click(Car,TEXT("RoadPlus"));
        Click(Car,TEXT("Invert"));
        if (!Commit(true)) return Fail(TEXT("Cannot save profile"));
        Close();
        if (!Enabled || Saved.Buttons[0]!=6 || Saved.Buttons[1]!=7 || Saved.LockPercent!=95 ||
            Saved.Gas.Axis!=3 || Saved.Brake.Axis!=2) return Fail(TEXT("Profile reload"));
        FWheelProfile Other=Saved;
        if (Saved.Feel.Weight!=150 || Saved.Feel.Road!=70 || Saved.ForcePercent!=65 ||
            !Saved.InvertForce || Saved.MotorForce(.25f)!=-.25f ||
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
        R.Buttons[8]=true;
        Send();
        Send();
        if (!Car.Movement()->GetHandbrakeInput()) return Fail(TEXT("Handbrake hold"));
        Send(true,false);
        if (Car.Movement()->GetHandbrakeInput()) return Fail(TEXT("Handbrake disconnect"));
        Send();
        if (Car.Movement()->GetHandbrakeInput()) return Fail(TEXT("Handbrake reconnect"));
        R.Buttons[8]=false;
        Send();
        Report.SetBoolField(TEXT("handbrake_binding_and_disconnect"),true);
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
        R.Wheel[3]=0;
        Send();
        LastForceTime=1.;
        HandleForceLoss(Car,EWheelForceResult::Interrupted);
        if (ForceFailed || Connected || Armed || Driving || LastForceTime || Car.Throttle!=0)
            return Fail(TEXT("Feedback interruption did not clear input"));
        Send();
        if (Armed || Car.Throttle!=0) return Fail(TEXT("Held throttle after feedback interruption"));
        R.Wheel[3]=1;
        Send();
        if (!Armed || !Driving || ForceFailed) return Fail(TEXT("Feedback did not recover"));
        HandleForceLoss(Car,EWheelForceResult::Failed);
        if (!ForceFailed) return Fail(TEXT("Motor failure was not latched"));
        ForceFailed=false;
        Report.SetBoolField(TEXT("simulated_feedback_recovery"),true);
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
    const auto Input=FWheelForceInput::Read(Car);
    const float Steering=Saved.Turn(Sample);
    const float Baseline=TestBaseline.Update(Input,Steering,1.f/60.f,50);
    const float Torque=Feedback.Update(Input,Steering,1.f/60.f,Saved.ForcePercent,Saved.Feel);
    if (!FMath::IsFinite(Torque) || FMath::Abs(Torque)>.65001f || Devices->ForceReady())
        return Fail(TEXT("Feedback limit or physical motor opened during test"));
    if (Seconds>=5.9f && Seconds<6.f) {
        Report.SetNumberField(TEXT("pad_force_at_50"),Baseline);
        Report.SetNumberField(TEXT("pad_restoring_force"),Torque);
        Report.SetNumberField(TEXT("force_percent"),Saved.ForcePercent);
        Report.SetNumberField(TEXT("weight_percent"),Saved.Feel.Weight);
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
    Car.DriveHillClimb();
    if (!Car.HillCourse) return Fail(TEXT("Missing hill course for shoulder test"));
    const auto& Course=*Car.HillCourse;
    Car.Hill.Segment=FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM);
    FTransform Pose=Course.Grid(Car.Hill.Segment);
    Pose.AddToTranslation(140.*Pose.GetUnitAxis(EAxis::Y));
    Car.SetActorTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
    Car.SetControls(0,1,0);
    Feedback={};
    return false;
}

// Roll from pavement onto the right shoulder using the mountain's real
// collision materials. No DirectInput device is acquired during this test.
bool FWinWheel::TestShoulder(ACarPawn& Car, float Seconds, FJsonObject& Report)
{
    if (Seconds<1.f) return false;
    const auto& Course=*Car.HillCourse;
    const auto Pose=Course.Grid(FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM));
    Car.Hill.HoldingGrid=false;
    Car.SetControls(0,0,0);
    Car.GetMesh()->SetPhysicsLinearVelocity(470.*Pose.GetUnitAxis(EAxis::X)+125.*Pose.GetUnitAxis(EAxis::Y));
    const auto Input=FWheelForceInput::Read(Car);
    const float Torque=Feedback.Update(Input,0,1.f/60.f,100);
    if (Input.Speed>3 && !Input.Tires[0].Roughness && !Input.Tires[2].Roughness) {
        const bool Right=Input.Tires[1].Roughness>0 || Input.Tires[3].Roughness>0;
        const TCHAR* Field=Right ? TEXT("shoulder_peak") : TEXT("pavement_peak");
        double Peak=0;
        Report.TryGetNumberField(Field,Peak);
        Report.SetNumberField(Field,FMath::Max(Peak,FMath::Abs(double(Torque))));
        if (Input.Tires[1].Roughness>0 && Input.Tires[3].Roughness>0)
            Report.SetBoolField(TEXT("right_wheels_on_shoulder"),true);
    }
    if (Seconds<2.3f) return false;
    double Shoulder=0, Pavement=0;
    if (!Report.TryGetNumberField(TEXT("pavement_peak"),Pavement) ||
        !Report.TryGetNumberField(TEXT("shoulder_peak"),Shoulder) ||
        !Report.HasField(TEXT("right_wheels_on_shoulder")) ||
        Shoulder<.1 || Shoulder<=Pavement || Devices->ForceReady())
        Report.SetStringField(TEXT("error"),TEXT("Shoulder crossing response"));
    return true;
}
