#include "CarLab.h"
#include "CarDrivingAudio.h"
#include "Audio.h"
#include "AudioDevice.h"
#include "AudioMixerDevice.h"
#include "AudioMixerPlatformNonRealtime.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FMixMeasurement
{
    float Rms = -1, Peak = 0, LeftRms = 0, RightRms = 0;
    float Seconds = 0, DifferenceRms = 0;
    float RollingRms = 0, OnsetRms = 0, SlidingRms = 0;
    int32 ToneHz = 0;
};

// Measure the master mix, including spatialization. Find its strongest tire-band
// tone in a Hann-windowed section using Goertzel bins spaced 10 Hz apart.
FMixMeasurement MeasureMix(FAudioDevice& Device, const FString& WavePath = {})
{
    FMixMeasurement Result;
    float Channels = 0, Rate = 0;
    const auto& Samples = Device.StopRecording(nullptr, Channels, Rate);
    const int32 Stride = int32(Channels);
    if (Stride < 1 || Rate < 8000 || Samples.Num() < Stride * Rate * .2f) return Result;
    double Sum = 0, Left = 0, Right = 0, Differences = 0;
    for (int32 I = 0; I < Samples.Num(); ++I)
    {
        const float Sample = Samples[I];
        if (!FMath::IsFinite(Sample)) return {};
        const double Power = double(Sample) * Sample;
        Sum += Power;
        if (I >= Stride) Differences += FMath::Square(double(Sample)-Samples[I-Stride]);
        if (I % Stride == 0) Left += Power;
        if (I % Stride == 1) Right += Power;
        Result.Peak = FMath::Max(Result.Peak, FMath::Abs(Sample));
    }
    Result.Rms = FMath::Sqrt(Sum / Samples.Num());
    Result.Seconds = Samples.Num()/(Stride*Rate);
    Result.DifferenceRms = FMath::Sqrt(Differences/(Samples.Num()-Stride));
    Result.LeftRms = FMath::Sqrt(Left / (Samples.Num() / Stride));
    Result.RightRms = FMath::Sqrt(Right / (Samples.Num() / Stride));
    if (WavePath.IsEmpty()) return Result;

    const int32 Frames = Samples.Num() / Stride;
    auto WindowRms = [&](int32 StartFrame, int32 EndFrame) {
        double Energy = 0;
        for (int32 I = StartFrame * Stride; I < EndFrame * Stride; ++I)
            Energy += double(Samples[I]) * Samples[I];
        return float(FMath::Sqrt(Energy / ((EndFrame - StartFrame) * Stride)));
    };
    Result.RollingRms = WindowRms(0, Frames / 10);
    Result.OnsetRms = WindowRms(Frames * 3 / 10, Frames * 4 / 10);
    Result.SlidingRms = WindowRms(Frames * 8 / 10, Frames);
    const int32 Window = FMath::Min(4096, Frames);
    const int32 Start = (Frames - Window) * 4 / 5;
    TArray<double> Mono;
    for (int32 I = 0; I < Window; ++I)
    {
        double Value = 0;
        for (int32 Ch = 0; Ch < Stride; ++Ch) Value += Samples[(Start + I) * Stride + Ch];
        Mono.Add(Value / Stride * (.5 - .5 * FMath::Cos(2. * UE_DOUBLE_PI * I / (Window - 1))));
    }
    double MaxPower = 0;
    for (int32 Hz = 380; Hz <= 1480; Hz += 10)
    {
        const double Coeff = 2. * FMath::Cos(2. * UE_DOUBLE_PI * Hz / Rate);
        double Z1 = 0, Z2 = 0;
        for (double X : Mono)
        {
            const double Z = X + Coeff * Z1 - Z2;
            Z2 = Z1; Z1 = Z;
        }
        const double Power = Z1*Z1 + Z2*Z2 - Coeff*Z1*Z2;
        if (Power > MaxPower) { MaxPower = Power; Result.ToneHz = Hz; }
    }
    TArray<int16> Pcm;
    Pcm.Reserve(Samples.Num());
    for (float Sample : Samples) Pcm.Add(int16(FMath::RoundToInt(FMath::Clamp(Sample,-1.f,1.f) * 32767)));
    TArray<uint8> Wave;
    SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Pcm.GetData()),Pcm.Num()*sizeof(int16),Stride,int32(Rate));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(WavePath),true);
    if (!FFileHelper::SaveArrayToFile(Wave,*WavePath)) return {};
    return Result;
}
}

void ACarLabGameMode::TickHillSoundTest(ACarPawn* Car)
{
    auto* Device = GetWorld()->GetAudioDeviceRaw();
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        Car->DriveHillClimbInView(ECarDriveView::Cockpit);
        if (!Device || !Car->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        Elapsed = 0.f;
    }
    // Render once per simulation tick for a real-time-length cockpit recording.
    auto* Mixer = static_cast<Audio::FMixerDevice*>(Device);
    auto* Backend = Mixer->GetAudioMixerPlatform();
    static const auto* AutoRender = IConsoleManager::Get().FindConsoleVariable(TEXT("au.nrt.RenderEveryTick"));
    if (Backend && Backend->IsNonRealtime() && AutoRender && !AutoRender->GetInt()) {
        Mixer->Update(true);
        static_cast<Audio::FMixerPlatformNonRealtime*>(Backend)->RenderAudio(GetWorld()->GetDeltaSeconds());
    }
    if (Elapsed<1.f) return;
    if (WorkflowStage==0) {
        Device->StartRecording(nullptr, 9.f);
        WorkflowStage = 1;
    }
    const auto& Course = *Car->HillCourse;
    const int32 Ahead = FMath::Min(Car->Hill.Segment+3, Course.Road.Num()-1);
    const FVector Aim = Car->GetActorTransform().InverseTransformPosition(Course.GetActorTransform().TransformPosition(Course.Road[Ahead]));
    const float Steer = FMath::Clamp(2.5*Aim.Y/FMath::Max(200.,Aim.X), -1., 1.);
    Car->SetControls(Elapsed<1.8f || Elapsed>6.6f ? 0.f : .92f, 0.f, Steer);
    if (Elapsed<9.f) return;
    const auto Mix = MeasureMix(*Device,FPaths::ProjectSavedDir()/TEXT("Tests")/(TestName+TEXT(".wav")));
    WorkflowReference->SetNumberField(TEXT("mix_peak"), Mix.Peak);
    WorkflowReference->SetNumberField(TEXT("mix_rms"), Mix.Rms);
    WorkflowReference->SetNumberField(TEXT("recording_s"), Mix.Seconds);
    WorkflowReference->SetNumberField(TEXT("distance_m"), Car->Hill.DistanceM);
    bWroteReport = true;
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Mix.Rms>.005 && Mix.Peak<.99 && Car->Hill.DistanceM>35.
        && FMath::Abs(Mix.Seconds-8.f)<.1f);
}

void ACarLabGameMode::TickHillGravelAudioTest(ACarPawn* Car)
{
    auto* Device = GetWorld()->GetAudioDeviceRaw();
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        Car->DriveHillClimbInView(ECarDriveView::Cockpit);
        if (!Device || !Car->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        Car->EngineVolume = 0;
        Car->TireVolume = 100;
    }
    const bool Shoulder = WorkflowStage>=3;
    const auto& Course = *Car->HillCourse;
    const int32 I = FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM);
    FTransform Pose = Course.Grid(I);
    if (WorkflowStage==0 || WorkflowStage==3) {
        Car->ResetCar();
        if (Shoulder) Pose.AddToTranslation(274.*Pose.GetUnitAxis(EAxis::Y));
        Car->SetActorTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Hill.Segment = I;
        Car->SetControls(0.f,1.f,0.f);
        Elapsed = 0.f;
        ++WorkflowStage;
        return;
    }
    if (Elapsed<1.f) return;
    // Match rolling speed and heading in both passes. Two wheels cross the
    // seam on the second pass. The recording uses live suspension contacts.
    Car->Hill.HoldingGrid = false;
    Car->SetControls(0.f,0.f,0.f);
    Car->GetMesh()->SetPhysicsLinearVelocity(275.*Pose.GetUnitAxis(EAxis::X));
    if (Elapsed<1.25f) return;
    if (WorkflowStage==1 || WorkflowStage==4) {
        Device->StartRecording(nullptr,1.f);
        ++WorkflowStage;
        return;
    }
    if (Elapsed<2.f) return;
    const auto Mix = MeasureMix(*Device);
    const TCHAR* Field = Shoulder ? TEXT("gravel_difference_rms") : TEXT("pavement_difference_rms");
    WorkflowReference->SetNumberField(Field, Mix.DifferenceRms);
    if (!Shoulder) { ++WorkflowStage; return; }
    const double Paved = WorkflowReference->GetNumberField(TEXT("pavement_difference_rms"));
    bWroteReport = true;
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Paved>0. && Mix.DifferenceRms>1.5*Paved && Mix.Peak<.99f);
}

void ACarLabGameMode::TickGripAudioTest(ACarPawn* Car)
{
    const bool Front = TestName == TEXT("grip_front");
    auto* Mesh = Car->GetMesh();
    auto* Device = GetWorld()->GetAudioDeviceRaw();
    if (!GripReport) GripReport = MakeShared<FJsonObject>();
    auto Fail = [&](const TCHAR* Reason) {
        GripReport->SetStringField(TEXT("error"), Reason);
        bWroteReport = true;
        WriteLabTest(TestName, GripReport.ToSharedRef(), false);
    };
    auto* Listener = GetWorld()->GetFirstPlayerController();
    if (!Device || !Listener) { Fail(TEXT("An audio device and listener are required")); return; }
    if (WorkflowStage == 0)
    {
        FString Text;
        TSharedPtr<FJsonObject> Course;
        if (!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Data/skidpad.json")))
            || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Course) || !Course)
        { Fail(TEXT("Skidpad configuration missing")); return; }
        Car->DrivePad();
        Car->SetActorLocation(FVector(100*Course->GetNumberField(TEXT("center_x_m")),100*Course->GetNumberField(TEXT("center_y_m")),
            15+100*Course->GetNumberField(TEXT("surface_height_m"))),false,nullptr,ETeleportType::TeleportPhysics);
        Car->CameraToggle();
        Car->EngineVolume = 0;
        Car->TireVolume = 100;
        const auto* FrontVoice = FindObject<UCarAxleAudio>(Car,TEXT("FrontTires"));
        const auto* RearVoice = FindObject<UCarAxleAudio>(Car,TEXT("RearTires"));
        if (!FrontVoice || !RearVoice || !FrontVoice->IsPlaying() || !RearVoice->IsPlaying()
            || FrontVoice->GetAttachParent()!=Mesh || RearVoice->GetAttachParent()!=Mesh
            || !FMath::IsNearlyEqual(FrontVoice->GetRelativeLocation().X - RearVoice->GetRelativeLocation().X,267.5,1.0)
            || Car->DriveView!=ECarDriveView::Hood || Car->CameraBoom->TargetArmLength!=0)
        { Fail(TEXT("Expected live, spatialized voices at both axles and the hood camera")); return; }
        ++WorkflowStage;
    }

    // Roll straight, then progressively yaw about the opposite axle while
    // recording. Chaos computes the slip at all four contact patches.
    if (Elapsed >= 1.f)
    {
        const int32 PivotWheel = Front ? 2 : 0;
        const auto& Wheels = Car->Movement()->WheelSetups;
        const FVector Pivot = (Mesh->GetSocketLocation(Wheels[PivotWheel].BoneName)
            + Mesh->GetSocketLocation(Wheels[PivotWheel+1].BoneName)) * .5;
        const float Ramp = FMath::Clamp((Elapsed - 2.25f) / 1.25f, 0.f, 1.f);
        const FVector Angular(0,0,1.85 * Ramp);
        const FVector Horizontal = FVector::CrossProduct(Angular,Mesh->GetCenterOfMass()-Pivot)
            + Car->GetActorForwardVector() * 360.f;
        Mesh->SetPhysicsLinearVelocity(FVector(Horizontal.X,Horizontal.Y,Mesh->GetPhysicsLinearVelocity().Z));
        Mesh->SetPhysicsAngularVelocityInRadians(Angular);
    }
    if (WorkflowStage == 1 && Elapsed >= 2.f)
    {
        Device->StartRecording(nullptr,2.f); ++WorkflowStage;
    }
    else if (WorkflowStage == 2)
    {
        for (int32 Axle=0; Axle<2; ++Axle)
        {
            float Skid=0;
            for (int32 Side=0; Side<2; ++Side)
            {
                const auto& Wheel=Car->Movement()->GetWheelState(2*Axle+Side);
                if (Wheel.bIsValid && Wheel.bInContact) Skid=FMath::Max(Skid,FMath::Abs(Wheel.SkidMagnitude));
            }
            GripSlipSum[Axle]+=Skid;
        }
        ++GripSamples;
        if (Elapsed >= 4.f)
        {
            const auto Mix=MeasureMix(*Device,FPaths::ProjectSavedDir()/TEXT("Tests")/(TestName+TEXT(".wav")));
            GripReport->SetNumberField(TEXT("front_slide_cm_s"),GripSlipSum[0]/GripSamples);
            GripReport->SetNumberField(TEXT("rear_slide_cm_s"),GripSlipSum[1]/GripSamples);
            GripReport->SetNumberField(TEXT("tire_rms"),Mix.Rms);
            GripReport->SetNumberField(TEXT("tire_peak"),Mix.Peak);
            GripReport->SetNumberField(TEXT("tire_tone_hz"),Mix.ToneHz);
            GripReport->SetNumberField(TEXT("rolling_rms"),Mix.RollingRms);
            GripReport->SetNumberField(TEXT("onset_rms"),Mix.OnsetRms);
            GripReport->SetNumberField(TEXT("sliding_rms"),Mix.SlidingRms);
            Car->TireVolume=0; ++WorkflowStage;
        }
    }
    else if (WorkflowStage == 3 && Elapsed >= 4.7f) { Device->StartRecording(nullptr,1.f); ++WorkflowStage; }
    else if (WorkflowStage == 4 && Elapsed >= 5.7f)
    {
        GripReport->SetNumberField(TEXT("muted_rms"),MeasureMix(*Device).Rms);
        Car->EngineVolume=100; ++WorkflowStage;
    }
    else if (WorkflowStage == 5 && Elapsed >= 6.4f) { Device->StartRecording(nullptr,1.f); ++WorkflowStage; }
    else if (WorkflowStage == 6 && Elapsed >= 7.4f)
    {
        GripReport->SetNumberField(TEXT("engine_only_rms"),MeasureMix(*Device).Rms);
        Car->EngineVolume = 0;
        Car->TireVolume = 100;
        // Look across the car from its left side. The front axle is now on
        // the listener's left, and the rear axle is on the listener's right.
        Listener->SetAudioListenerOverride(Mesh, FVector(-300,0,80), FRotator(0,90,0));
        ++WorkflowStage;
    }
    else if (WorkflowStage == 7 && Elapsed >= 8.2f) { Device->StartRecording(nullptr,1.f); ++WorkflowStage; }
    else if (WorkflowStage == 8 && Elapsed >= 9.2f)
    {
        const auto Side = MeasureMix(*Device);
        Listener->ClearAudioListenerOverride();
        GripReport->SetNumberField(TEXT("side_listener_left_rms"),Side.LeftRms);
        GripReport->SetNumberField(TEXT("side_listener_right_rms"),Side.RightRms);
        const float Tone=GripReport->GetNumberField(TEXT("tire_tone_hz"));
        const float Rms=GripReport->GetNumberField(TEXT("tire_rms"));
        const float Onset=GripReport->GetNumberField(TEXT("onset_rms"));
        const bool Passed = GripSlipSum[Front?0:1] > 3*GripSlipSum[Front?1:0]
            && GripSlipSum[Front?0:1]/GripSamples > 180 && Rms>.003f
            && GripReport->GetNumberField(TEXT("tire_peak")) < .99 && (Front ? Tone>=950 && Tone<=1360 : Tone>=465 && Tone<=720)
            && GripReport->GetNumberField(TEXT("rolling_rms")) > .0001 && Onset > 1.5 * GripReport->GetNumberField(TEXT("rolling_rms"))
            && GripReport->GetNumberField(TEXT("sliding_rms")) > 1.3 * Onset
            && GripReport->GetNumberField(TEXT("muted_rms")) >= 0 && GripReport->GetNumberField(TEXT("muted_rms"))<Rms*.05
            && GripReport->GetNumberField(TEXT("engine_only_rms"))>.003
            && Side.LeftRms>.001f && Side.RightRms>.001f
            && (Front ? Side.LeftRms>1.15f*Side.RightRms : Side.RightRms>1.15f*Side.LeftRms);
        bWroteReport=true;
        WriteLabTest(TestName,GripReport.ToSharedRef(),Passed);
    }
}
