#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "WinWheelForce.h"

class ACarPawn;
class ACarLabHUD;
class FJsonObject;

struct FWheelSample
{
    // X, Y, Z, Rx, Ry, Rz, slider 0, slider 1 from each selected device.
    float Wheel[8]{};
    float Pedals[8]{};
    bool Buttons[128]{};
};

struct FWheelRange
{
    int32 Axis = -1;
    float Rest = 0, Full = 0;
    bool Valid() const;
    float Pedal(const FWheelSample& Sample, float Deadzone) const;
};

struct FWheelProfile
{
    FWheelRange Steering, Gas, Brake, Clutch;
    float Left = 0;
    int32 SteeringDead = 2, PedalDead = 3, LockPercent = 100, BrakePercent = 100;
    int32 ForcePercent = 0;
    FWheelFeel Feel;
    bool InvertForce = false;
    float MotorForce(float Torque) const;
    enum { Up, Down, Reverse, Camera, Restart, Rejoin, Handbrake, Count };
    int32 Buttons[Count] = {-1,-1,-1,-1,-1,-1,-1};
    bool Valid(bool SeparatePedals) const;
    float Turn(const FWheelSample& Sample) const;
    TSharedRef<FJsonObject> ToJson() const;
    bool Save(const FString& Path) const;
    bool Load(const FString& Path, bool SeparatePedals);
};

struct FWinWheelDevices;
enum class EWheelForceResult { Sent, Interrupted, Failed };

struct FWinWheel
{
    explicit FWinWheel(bool IsTest);
    ~FWinWheel();
    void Tick(ACarPawn& Car, bool Human);
    bool Click(ACarPawn& Car, FName Name);
    bool Draw(ACarLabHUD& HUD, ACarPawn& Car, float Width, float Height);
    bool Test(ACarPawn& Car, float Seconds, FJsonObject& Report);
    bool Driving = false;
    void Navigate(ACarPawn& Car, FKey Key);
    FName FocusedButton() const { return Focus; }

private:
    enum class EStep { Idle, Rest, Left, Right, Gas, Brake, Clutch };
    EStep Step = EStep::Idle;
    TUniquePtr<FWinWheelDevices> Devices;
    FWheelProfile Saved, Draft;
    FWheelForce Feedback;
    FString ForceChannels;
    FWheelForce TestBaseline; // Same test-pad inputs at the original 50% limit.
    float PeakForce = 0;
    bool ForceFailed = false;
    double LastForceTime = 0;
    FWheelSample Sample, Rest, Previous;
    FString WheelId, PedalId, WheelName, PedalName, Message;
    FString Directory;
    bool Panel = false, Connected = false, Enabled = false, Armed = false, TestStarted = false;
    TArray<FName> Navigation;
    FName Focus;
    TWeakObjectPtr<class APlayerController> PanelOwner;
    TWeakObjectPtr<class UInputComponent> PanelInput;
    int32 Listening = -1;
    double NextScan = 0;
    FString ProfilePath() const;
    void Select(const FString& Wheel, const FString& Pedals);
    void Scan();
    void Close();
    bool Capture();
    bool Commit(bool Enable);
    void HandleForceLoss(ACarPawn& Car, EWheelForceResult Result);
    void Process(ACarPawn& Car, bool Human, bool Available, const FWheelSample& Reading);
    bool TestShoulder(ACarPawn& Car, float Seconds, FJsonObject& Report);
    friend class ACarPawn;
};
