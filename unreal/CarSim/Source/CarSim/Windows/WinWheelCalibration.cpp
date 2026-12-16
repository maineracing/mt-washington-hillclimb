#include "WinWheel.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    constexpr float MinTravel = .12f;

    float AboveDeadzone(float Value, float Deadzone)
    {
        return FMath::Clamp((Value-Deadzone)/(1.f-Deadzone),0.f,1.f);
    }

    int32 MovedAxis(const float* Start, const float* Current)
    {
        // Reject ambiguous captures (e.g. two pressed pedals) rather than guessing.
        int32 Axis = -1;
        for (int32 I=0; I<8; ++I) {
            if (FMath::Abs(Current[I]-Start[I]) < MinTravel) continue;
            if (Axis!=-1) return -1;
            Axis=I;
        }
        return Axis;
    }
}

bool FWheelRange::Valid() const
{
    return Axis>=0 && Axis<8 && Rest>=0 && Rest<=1 && Full>=0 && Full<=1 &&
        FMath::Abs(Full-Rest)>=MinTravel;
}

float FWheelRange::Pedal(const FWheelSample& Sample, float Deadzone) const
{
    return Valid() ? AboveDeadzone((Sample.Pedals[Axis]-Rest)/(Full-Rest),Deadzone) : 0.f;
}

bool FWheelProfile::Valid(bool SeparatePedals) const
{
    if (ForcePercent<0 || ForcePercent>FWheelForce::MaxPercent || !Feel.Valid()) return false;
    if (!Steering.Valid() || !FWheelRange{Steering.Axis,Steering.Rest,Left}.Valid() ||
        (Left-Steering.Rest)*(Steering.Full-Steering.Rest)>=0 ||
        !Gas.Valid() || !Brake.Valid() || Gas.Axis==Brake.Axis) return false;
    if (Clutch.Axis!=-1 && (!Clutch.Valid() || Clutch.Axis==Gas.Axis || Clutch.Axis==Brake.Axis)) return false;
    if (!SeparatePedals && (Steering.Axis==Gas.Axis || Steering.Axis==Brake.Axis || Steering.Axis==Clutch.Axis)) return false;
    if (SteeringDead<0 || SteeringDead>20 || PedalDead<0 || PedalDead>20 ||
        LockPercent<30 || LockPercent>100 || BrakePercent<25 || BrakePercent>100) return false;
    for (int32 I=0; I<Count; ++I) {
        if (Buttons[I]<-1 || Buttons[I]>=128) return false;
        for (int32 J=0; J<I; ++J)
            if (Buttons[I]>=0 && Buttons[I]==Buttons[J]) return false;
    }
    return true;
}

float FWheelProfile::Turn(const FWheelSample& Sample) const
{
    if (!Steering.Valid()) return 0;
    const float Delta = Sample.Wheel[Steering.Axis]-Steering.Rest;
    const bool Right = Delta*(Steering.Full-Steering.Rest)>0;
    const float Range = FMath::Abs((Right ? Steering.Full : Left)-Steering.Rest);
    if (Range<MinTravel) return 0;
    const float Travel = FMath::Abs(Delta)/(Range*LockPercent*.01f);
    return (Right ? 1.f : -1.f)*AboveDeadzone(Travel,SteeringDead*.01f);
}

float FWheelProfile::MotorForce(float Torque) const
{
    return ((Steering.Full<Steering.Rest)!=InvertForce) ? -Torque : Torque;
}

TSharedRef<FJsonObject> FWheelProfile::ToJson() const
{
    auto Data=MakeShared<FJsonObject>();
    auto Put=[&](const FString& Key, const FWheelRange& R) {
        Data->SetNumberField(Key+TEXT("Axis"),R.Axis);
        Data->SetNumberField(Key+TEXT("Rest"),R.Rest);
        Data->SetNumberField(Key+TEXT("Full"),R.Full);
    };
    Put(TEXT("wheel"),Steering);
    Put(TEXT("gas"),Gas);
    Put(TEXT("brake"),Brake);
    Put(TEXT("clutch"),Clutch);
    Data->SetNumberField(TEXT("left"),Left);
    Data->SetNumberField(TEXT("steeringDead"),SteeringDead);
    Data->SetNumberField(TEXT("pedalDead"),PedalDead);
    Data->SetNumberField(TEXT("lockPercent"),LockPercent);
    Data->SetNumberField(TEXT("brakePercent"),BrakePercent);
    Data->SetNumberField(TEXT("forcePercent"),ForcePercent);
    Data->SetNumberField(TEXT("weightPercent"),Feel.Weight);
    Data->SetNumberField(TEXT("roadPercent"),Feel.Road);
    Data->SetBoolField(TEXT("invertForce"),InvertForce);
    for (int32 I=0; I<Count; ++I)
        Data->SetNumberField(FString::Printf(TEXT("button%d"),I),Buttons[I]);
    return Data;
}

bool FWheelProfile::Save(const FString& Path) const
{
    const auto Data=ToJson();
    FString Json;
    const FString Temp=Path+TEXT(".tmp");
    return FJsonSerializer::Serialize(Data,TJsonWriterFactory<>::Create(&Json)) &&
        FFileHelper::SaveStringToFile(Json,*Temp) && IFileManager::Get().Move(*Path,*Temp,true);
}

bool FWheelProfile::Load(const FString& Path, bool SeparatePedals)
{
    FString Json;
    TSharedPtr<FJsonObject> Data;
    if (!FFileHelper::LoadFileToString(Json,*Path) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Data) || !Data) return false;
    FWheelProfile P;
    auto Get=[&](const FString& Key, FWheelRange& R) {
        return Data->TryGetNumberField(Key+TEXT("Axis"),R.Axis) &&
            Data->TryGetNumberField(Key+TEXT("Rest"),R.Rest) &&
            Data->TryGetNumberField(Key+TEXT("Full"),R.Full);
    };
    if (!Get(TEXT("wheel"),P.Steering) || !Get(TEXT("gas"),P.Gas) ||
        !Get(TEXT("brake"),P.Brake) || !Get(TEXT("clutch"),P.Clutch) ||
        !Data->TryGetNumberField(TEXT("left"),P.Left) ||
        !Data->TryGetNumberField(TEXT("steeringDead"),P.SteeringDead) ||
        !Data->TryGetNumberField(TEXT("pedalDead"),P.PedalDead) ||
        !Data->TryGetNumberField(TEXT("lockPercent"),P.LockPercent) ||
        !Data->TryGetNumberField(TEXT("brakePercent"),P.BrakePercent)) return false;
    for (int32 I=0; I<Count; ++I) {
        const FString Key=FString::Printf(TEXT("button%d"),I);
        if (I==Handbrake && !Data->HasField(Key)) continue;
        if (!Data->TryGetNumberField(Key,P.Buttons[I])) return false;
    }
    // Profiles from the calibration build have neither field. Fail closed
    // on incomplete settings without discarding working pedal calibration.
    int32 Strength=0;
    bool Invert=false;
    if (Data->TryGetNumberField(TEXT("forcePercent"),Strength) &&
        Strength>=0 && Strength<=FWheelForce::MaxPercent &&
        Data->TryGetBoolField(TEXT("invertForce"),Invert)) {
        P.ForcePercent=Strength;
        P.InvertForce=Invert;
        FWheelFeel FeelValues;
        if (Data->TryGetNumberField(TEXT("weightPercent"),FeelValues.Weight) &&
            Data->TryGetNumberField(TEXT("roadPercent"),FeelValues.Road) && FeelValues.Valid())
            P.Feel=FeelValues;
    }
    if (!P.Valid(SeparatePedals)) return false;
    *this=P;
    return true;
}

bool FWinWheel::Capture()
{
    if (!Connected || Step==EStep::Idle) return false;
    Message.Reset();
    if (Step==EStep::Rest) {
        Rest=Sample;
        Step=EStep::Left;
    } else if (Step==EStep::Left) {
        const int32 I=MovedAxis(Rest.Wheel,Sample.Wheel);
        if (I<0) { Message=TEXT("Turn only the wheel, then hold it at full left."); return false; }
        Draft.Steering={I,Rest.Wheel[I],Rest.Wheel[I]};
        Draft.Left=Sample.Wheel[I];
        Step=EStep::Right;
    } else if (Step==EStep::Right) {
        const int32 I=Draft.Steering.Axis;
        if (MovedAxis(Rest.Wheel,Sample.Wheel)!=I ||
            (Sample.Wheel[I]-Draft.Steering.Rest)*(Draft.Left-Draft.Steering.Rest)>=0) {
            Message=TEXT("Hold the wheel at the opposite lock. Keep pedals released.");
            return false;
        }
        Draft.Steering.Full=Sample.Wheel[I];
        Step=EStep::Gas;
    } else {
        const int32 I=MovedAxis(Rest.Pedals,Sample.Pedals);
        if (I<0 || (PedalId.IsEmpty() && I==Draft.Steering.Axis) ||
            (Step!=EStep::Gas && I==Draft.Gas.Axis) || (Step==EStep::Clutch && I==Draft.Brake.Axis)) {
            Message=TEXT("Use one pedal at a time. Center the wheel and check that pedals use separate axes.");
            return false;
        }
        const FWheelRange Range{I,Rest.Pedals[I],Sample.Pedals[I]};
        if (Step==EStep::Gas) {
            Draft.Gas=Range;
            Step=EStep::Brake;
        } else if (Step==EStep::Brake) {
            Draft.Brake=Range;
            Draft.Clutch={};
            Step=EStep::Clutch;
        } else {
            Draft.Clutch=Range;
            Step=EStep::Idle;
        }
    }
    return true;
}
