#include "CarDrivingAudio.h"
#include "CarRoadSurface.h"
#include "CarDirtGround.h"
#include "CarHillFilm.h"
#include "CarLab.h"
#include "TireAudio.h"
#include "CarSoundBounds.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/TripleBuffer.h"
#include "DSP/Filter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include <atomic>

// The game thread publishes targets. Only the mixer owns oscillators and filters.
struct FCarAudioControls
{
    std::atomic<float> Shift{8050}, MaxRev{9500}, Demand{0};
    std::atomic<float> Rpm{900}, Load{0}, EngineGain{0}, Impact{0};
};

struct FCarTireControls
{
    // Publish all surface weights together when a wheel crosses a seam.
    // One game-thread writer and one mixer reader per axle.
    struct FFrame
    {
        TireAudio::FLevels Levels;
        float LeftGain=0, RightGain=0;
    };
    TTripleBuffer<FFrame> Frames;
};

namespace
{
constexpr int32 TableSize = 2048;

class FCarSoundGenerator final : public ISoundGenerator
{
public:
    FCarSoundGenerator(TSharedRef<FCarAudioControls, ESPMode::ThreadSafe> InControls, float Rate)
        : Controls(MoveTemp(InControls)), Dt(1.f / CarSound::SampleRate(Rate))
    {
        const float SampleRate=CarSound::SampleRate(Rate);
        Response = 1.f - FMath::Exp(-Dt / .022f);
        SpoolResponse = 1.f - FMath::Exp(-Dt / .22f);
        ExhaustBody.Init(SampleRate, 1, Audio::EBiquadFilter::Bandpass, 145.f, 1.35f);
        IntakeBody.Init(SampleRate, 1, Audio::EBiquadFilter::Bandpass, 680.f, 1.15f);
        RoadFilter = 1.f - FMath::Exp(-2.f * PI * 270.f * Dt);
        TreadFilter = 1.f - FMath::Exp(-2.f * PI * 1800.f * Dt);
        ThumpDecay = FMath::Exp(-Dt / .085f);
        AttackDecay = FMath::Exp(-Dt / .003f);

        // One four-stroke cycle, with four exhaust pulses. Different collector
        // delays and pulse strengths give the exhaust its offbeat idle burble.
        constexpr float Timing[] = {0.f, .218f, .504f, .733f};
        constexpr float Strength[] = {1.f, .83f, .96f, .72f};
        float Mean = 0;
        for (int32 I = 0; I < TableSize; ++I)
        {
            const float Phase = float(I) / TableSize;
            Sine[I] = FMath::Sin(2.f * PI * Phase);
            Exhaust[I] = 0;
            for (int32 Cylinder = 0; Cylinder < 4; ++Cylinder)
            {
                const float Age = FMath::Frac(1.f + Phase - Timing[Cylinder]);
                const float Pulse = FMath::Exp(-Age * 27.f) - FMath::Exp(-Age * 285.f);
                Exhaust[I] += Strength[Cylinder] * Pulse * (1.f + .36f * FMath::Cos(75.f * Age));
            }
            Mean += Exhaust[I];
        }
        for (int32 I = 0; I < TableSize; ++I)
            Exhaust[I] -= Mean / TableSize;
        Exhaust[TableSize] = Exhaust[0];
        Sine[TableSize] = Sine[0];
    }

    virtual int32 GetNumChannels() const override { return 1; }

    virtual int32 OnGenerateAudio(float* Out, int32 Count) override
    {
        const float TargetRpm = Controls->Rpm.load(std::memory_order_relaxed);
        const float TargetLoad = Controls->Load.load(std::memory_order_relaxed);
        const float TargetGain = Controls->EngineGain.load(std::memory_order_relaxed);
        const float Shift=FMath::Max(1000.f,Controls->Shift.load(std::memory_order_relaxed));
        const float Ceiling=FMath::Max(Shift,Controls->MaxRev.load(std::memory_order_relaxed));
        const float Pedal=Controls->Demand.load(std::memory_order_relaxed);
        // Audio only. Hysteresis rides through solver jitter, never through a lift.
        Cutting=Pedal>.55f && TargetRpm>=Ceiling*(Cutting?.966f:.989f);
        const float Impact = Controls->Impact.exchange(0.f, std::memory_order_relaxed);
        if (Impact > 0)
        {
            Thump += Impact;
            Attack += Impact;
        }
        for (int32 I = 0; I < Count; ++I)
        {
            Rpm += Response * (TargetRpm - Rpm);
            Load += Response * (TargetLoad - Load);
            Gain += Response * (TargetGain - Gain);

            NoiseSeed = 1664525u * NoiseSeed + 1013904223u;
            const float Noise = float(NoiseSeed >> 8) / 8388608.f - 1.f;
            LowNoise += RoadFilter * (Noise - LowNoise);
            TreadNoise += TreadFilter * (Noise - TreadNoise);
            const float BandNoise = TreadNoise - LowNoise;

            Demand+=Response*(Pedal-Demand);
            if(Cutting) CutPhase=FMath::Frac(CutPhase+Dt*11.3f);
            else CutPhase=0;
            Cut+=FMath::Min(1.f,Dt*340.f)*((Cutting && CutPhase<.47f?1.f:0.f)-Cut);
            EnginePhase = FMath::Frac(EnginePhase + Dt * Rpm * (1.f-.023f*Cut) / 120.f * (1.f + .018f * LowNoise));
            const float Pulse = CarSound::Lookup(Exhaust, EnginePhase);
            const float Revs = FMath::Clamp((Rpm - 1550.f) / 3600.f, 0.f, 1.f);
            // Pipe resonances stay at the same frequencies as the firing pulses
            // sweep through them. Intake turbulence opens up under engine load.
            float ExhaustNote, IntakeNote;
            ExhaustBody.ProcessAudioFrame(&Pulse, &ExhaustNote);
            const float Breath = Pulse + (.12f + .7f*Load) * (.18f + FMath::Abs(Pulse)) * Noise;
            IntakeBody.ProcessAudioFrame(&Breath, &IntakeNote);
            const float BoostTarget = Revs * Load;
            Spool += SpoolResponse * (BoostTarget - Spool);
            const float LiftAir = FMath::Max(0.f, Spool - BoostTarget);
            TurboPhase = FMath::Frac(TurboPhase + Dt*(820.f + 1430.f*Spool));
            const float Air = .018f*Spool*Spool*CarSound::Lookup(Sine, TurboPhase) + .36f*LiftAir*BandNoise;
            const float Stock =  ((.26f+.38f*Load)*Pulse + (.24f+.64f*Load)*ExhaustNote
                + (.04f+.92f*Load)*IntakeNote + Air);

            // Add combustion orders, phase-locked to the existing four-stroke cycle.
            const float Rise=FMath::SmoothStep(.70f*Shift,Shift,Rpm);
            const float Pull=FMath::SmoothStep(.22f,.80f,Demand);
            const float Fire=EnginePhase*4.f;
            const float Body=CarSound::Lookup(Sine,FMath::Frac(Fire+.08f));
            const float Edge=CarSound::Lookup(Sine,FMath::Frac(2.f*Fire+.15f))
                           +.48f*CarSound::Lookup(Sine,FMath::Frac(3.f*Fire+.22f))
                           +.23f*CarSound::Lookup(Sine,FMath::Frac(5.f*Fire+.25f));
            const float Note=Stock*(1.f+.19f*Pull+.17f*Pull*Rise)
                            +Pull*((.038f+.065f*Rise)*Body+Rise*.084f*Edge);
            const float Engine=Gain*(Note*(1.f-.86f*Cut)+Cut*.018f*BandNoise);
            Thump *= ThumpDecay;
            Attack *= AttackDecay;
            ThumpPhase = FMath::Frac(ThumpPhase + Dt * (52.f + 38.f * Thump));
            const float Knock = (Thump - Attack) * (.31f * CarSound::Lookup(Sine, ThumpPhase) + .42f * TreadNoise);
            const float Mix = Engine + Knock;
            const float Sample=1.8f*Mix;
            const float Hot=FMath::Max(0.f,FMath::Abs(Sample)-.68f);
            Out[I]=Hot>0.f && Pull>0.f ? FMath::Sign(Sample)*(.68f+.29f*Hot/(.29f+Hot))
                                       : FMath::Clamp(Sample,-.98f,.98f);
        }
        return Count;
    }

private:
    TSharedRef<FCarAudioControls, ESPMode::ThreadSafe> Controls;
    const float Dt;
    float Exhaust[TableSize + 1], Sine[TableSize + 1];
    Audio::FBiquadFilter ExhaustBody, IntakeBody;
    float Response, SpoolResponse, RoadFilter, TreadFilter, ThumpDecay, AttackDecay;
    bool Cutting=false;
    float Demand=0.f,CutPhase=0.f,Cut=0.f;
    float EnginePhase = 0, ThumpPhase = 0;
    float Rpm = 900, Load = 0, Gain = 0;
    float Spool = 0, TurboPhase = 0;
    float LowNoise = 0, TreadNoise = 0, Thump = 0, Attack = 0;
    uint32 NoiseSeed = 0x45a2d7u;
};
// Each axle renders directly to listener-relative stereo. The two timbres also
// distinguish axles when both are on the listener's centerline in the hood view.
class FCarTireGenerator final : public ISoundGenerator
{
public:
    FCarTireGenerator(TSharedRef<FCarTireControls, ESPMode::ThreadSafe> InControls, bool bFront, float Rate)
        : Controls(MoveTemp(InControls)), Voice(bFront,Rate), Smooth(1.f-FMath::Exp(-1.f/(CarSound::SampleRate(Rate)*.035f)))
    {
    }
    virtual int32 GetNumChannels() const override { return 2; }
    virtual int32 OnGenerateAudio(float* Out, int32 Count) override
    {
        const auto& Frame = Controls->Frames.SwapAndRead();
        for (int32 I = 0; I + 1 < Count; I += 2)
        {
            LeftGain += Smooth * (Frame.LeftGain - LeftGain);
            RightGain += Smooth * (Frame.RightGain - RightGain);
            const float Sample = Voice.Next(Frame.Levels);
            Out[I] = LeftGain * Sample;
            Out[I+1] = RightGain * Sample;
        }
        if (Count % 2) Out[Count-1] = 0;
        return Count;
    }
private:
    TSharedRef<FCarTireControls, ESPMode::ThreadSafe> Controls;
    TireAudio::FVoice Voice;
    const float Smooth;
    float LeftGain = 0, RightGain = 0;
};

}

UCarAxleAudio::UCarAxleAudio(const FObjectInitializer& Initializer)
    : Super(Initializer), Controls(MakeShared<FCarTireControls, ESPMode::ThreadSafe>())
{
    NumChannels = 2;
    bAllowSpatialization = false; // The generator has already positioned this stereo pair.
}

ISoundGeneratorPtr UCarAxleAudio::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FCarTireGenerator, ESPMode::ThreadSafe>(Controls.ToSharedRef(), bFrontAxle, Params.SampleRate);
}

void UCarAxleAudio::SetInputs(const TireAudio::FLevels& Levels, float Gain, const FVector& ListenerPosition,
    const FVector& ListenerFront, const FVector& ListenerRight)
{
    const FVector Offset = GetComponentLocation() - ListenerPosition;
    const float Distance = Offset.Size();
    const FVector Direction = Distance > SMALL_NUMBER ? Offset / Distance : FVector::ZeroVector;
    const float Pan = FMath::Clamp(float(Direction.Dot(ListenerRight)), -1.f, 1.f);
    const float Behind = FMath::Max(0.f, -float(Direction.Dot(ListenerFront)));
    const float Level = Gain * (1.f - .18f * Behind) / (1.f + .0003f * Distance);
    Controls->Frames.WriteAndSwap({Levels, Level * FMath::Sqrt(.5f * (1.f - Pan)),
        Level * FMath::Sqrt(.5f * (1.f + Pan))});
}

void UCarDrivingAudio::StartVehicleAudio(const UChaosWheeledVehicleMovementComponent& Movement)
{
    auto* Mesh = Cast<USkeletalMeshComponent>(GetAttachParent());
    if (!Mesh || !IsValid(GetOwner()) || Movement.WheelSetups.Num() < 4) return;
    for (int32 Axle = 0; Axle < 2; ++Axle)
    {
        const auto& Left = Movement.WheelSetups[2 * Axle];
        const auto& Right = Movement.WheelSetups[2 * Axle + 1];
        const FVector Midpoint = .5 * (Mesh->GetSocketTransform(Left.BoneName, RTS_Component).GetLocation()
            + Left.AdditionalOffset + Mesh->GetSocketTransform(Right.BoneName, RTS_Component).GetLocation() + Right.AdditionalOffset);
        UCarAxleAudio* Tire = NewObject<UCarAxleAudio>(GetOwner(), Axle == 0 ? TEXT("FrontTires") : TEXT("RearTires"));
        Tire->SetFrontAxle(Axle == 0);
        Tire->SetupAttachment(Mesh);
        Tire->SetRelativeLocation(Midpoint);
        Tire->RegisterComponent();
        Tire->Start();
        Axles[Axle] = Tire;
    }
    Start();
}

UCarDrivingAudio::UCarDrivingAudio(const FObjectInitializer& Initializer)
    : Super(Initializer), Controls(MakeShared<FCarAudioControls, ESPMode::ThreadSafe>())
{
    NumChannels = 1;
    bAllowSpatialization = false;
}

ISoundGeneratorPtr UCarDrivingAudio::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FCarSoundGenerator, ESPMode::ThreadSafe>(Controls.ToSharedRef(), Params.SampleRate);
}

void UCarDrivingAudio::ResetContacts()
{
    for (float& Length : PreviousLength)
        Length = 1.f;
    PendingImpact = 0;
    Controls->Impact.store(0.f, std::memory_order_relaxed);
    ImpactCooldown = .35f; // Ignore suspension resets when spawning or moving between facilities.
}

void UCarDrivingAudio::ChassisImpact(float VelocityChangeCmS)
{
    PendingImpact = FMath::Max(PendingImpact, FMath::Clamp((VelocityChangeCmS - 75.f) / 425.f, 0.f, 1.f));
}

void UCarDrivingAudio::UpdateVehicle(UChaosWheeledVehicleMovementComponent& Movement, bool bGarage, float Delta, float EngineGain, float TireGain, uint8 LooseWheels)
{
    if (!IsValid(Movement.GetOwner()) || !GetWorld()) return;
    const float Speed = Movement.GetOwner()->GetVelocity().Size2D(); // cm/s, including reverse and sideways motion
    using TireAudio::ESurface;
    const auto* Car = Cast<ACarPawn>(Movement.GetOwner());
    const bool Winter = Car && Car->OnSnow();
    int32 PavedContacts[2] = {};
    TireAudio::FLevels Levels[2];
    const auto& Output = Movement.PhysicsVehicleOutput();
    for (int32 I = 0; I < FMath::Min(Movement.Wheels.Num(), 4); ++I)
    {
        const FWheelStatus& Wheel = Movement.GetWheelState(I);
        const float Length = Wheel.bInContact ? Wheel.NormalizedSuspensionLength : 1.f;
        if (Wheel.bIsValid && Wheel.bInContact)
        {
            const int32 Axle = I / 2; // Vehicle wheel order is FL, FR, RL, RR.
            ESurface Surface = ESurface::Pavement;
            if (Winter) Surface = ESurface::Snow;
            else if (LooseWheels & (1 << I))
                Surface = Wheel.PhysMaterial.IsValid() && Wheel.PhysMaterial->GetFName()==CarRoadSurface::Gravel()
                    ? ESurface::Gravel : ESurface::Dirt;
            else ++PavedContacts[Axle];
            if (!bGarage && Output && Movement.Wheels[I])
            {
                const auto& Tire = *Movement.Wheels[I];
                const float Tread = Tire.GetWheelAngularVelocity() * Tire.WheelRadius * .01f;
                Levels[Axle].Add({Wheel.SpringForce*.01f, Tread, Wheel.SlipMagnitude*.01f,
                    Wheel.SkidMagnitude*.01f, FMath::RadiansToDegrees(Wheel.SlipAngle), Wheel.BrakeTorque>20.f, Surface,
                    Winter ? DirtGround::Wetness(Wheel.ContactPoint) : 0.f});
            }
            if (Delta > SMALL_NUMBER)
            {
                const float CompressionRate = (PreviousLength[I] - Length) / Delta;
                PendingImpact = FMath::Max(PendingImpact, FMath::Clamp((CompressionRate - 2.5f) / 10.f, 0.f, .85f));
            }
        }
        PreviousLength[I] = Length;
    }
    ImpactCooldown = FMath::Max(0.f, ImpactCooldown - Delta);
    if (!bGarage && ImpactCooldown == 0.f && PendingImpact > .08f)
    {
        Controls->Impact.store(PendingImpact, std::memory_order_relaxed);
        ImpactCooldown = .09f;
    }
    PendingImpact = 0;
    FVector ListenerPosition = Movement.GetOwner()->GetActorLocation();
    FVector ListenerFront = Movement.GetOwner()->GetActorForwardVector();
    FVector ListenerRight = Movement.GetOwner()->GetActorRightVector();
    if (const auto* Controller = GetWorld()->GetFirstPlayerController())
        Controller->GetAudioListenerPosition(ListenerPosition, ListenerFront, ListenerRight);
    for (int32 Axle = 0; Axle < 2; ++Axle)
    {
        if (!bGarage)
            Levels[Axle].Pavement = .5f * PavedContacts[Axle] * FMath::Clamp(Speed / 2400.f, 0.f, 1.f);
        if (!IsValid(Axles[Axle])) continue;
        Axles[Axle]->SetInputs(Levels[Axle], TireGain,
            ListenerPosition, ListenerFront, ListenerRight);
    }
    Controls->Shift.store(float(Movement.TransmissionSetup.ChangeUpRPM),std::memory_order_relaxed);
    Controls->MaxRev.store(float(Movement.EngineSetup.MaxRPM),std::memory_order_relaxed);
    Controls->Demand.store(!bGarage && Output && Output->CurrentGear!=0 ?
        FMath::Clamp(Movement.GetThrottleInput(),0.f,1.f):0.f,std::memory_order_relaxed);
    Controls->Rpm.store(FMath::Clamp(Movement.GetEngineRotationSpeed(), float(Movement.EngineSetup.EngineIdleRPM),
        float(Movement.EngineSetup.MaxRPM)), std::memory_order_relaxed);
    Controls->EngineGain.store(EngineGain * (bGarage ? .6f : 1.f), std::memory_order_relaxed);
    const float Load = Output && !bGarage && Output->CurrentGear!=0
        ? FMath::Clamp(Output->EngineTorque/FMath::Max(1.f, Movement.EngineSetup.MaxTorque), 0.f, 1.f) : 0.f;
    Controls->Load.store(Load, std::memory_order_relaxed);
}

// Offline rendering uses the driving generators without depending on the sound
// device clock. Save a mono engine stem and a stereo tread stem at 48 kHz.
bool FCarHillFilm::Sound(const FString& Directory)
{
    if (!FPaths::FileExists(Directory/TEXT("sound.bin"))) return true;
    TArray<uint8> Input;
    if (!FFileHelper::LoadFileToArray(Input,*(Directory/TEXT("sound.bin"))) || Input.Num()%(5*sizeof(float))) return false;
    if (Input.IsEmpty()) return false;
    const int32 FrameCount=Input.Num()/(5*sizeof(float));
    const bool NoteSweep=FParse::Param(FCommandLine::Get(),TEXT("NoteSweep"));
    const bool Fixture=NoteSweep || FParse::Param(FCommandLine::Get(),TEXT("StockSweep"));
    float Row[5];
    for (int32 N=0; N<FrameCount; ++N) {
        FMemory::Memcpy(Row,Input.GetData()+N*sizeof(Row),sizeof(Row));
        if (!CarSound::ValidFrame(Row,NoteSweep)) return false;
    }
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*(Directory/TEXT("stems.f32"))));
    if (!Output) return false;
    auto Engine=MakeShared<FCarAudioControls,ESPMode::ThreadSafe>();
    auto Front=MakeShared<FCarTireControls,ESPMode::ThreadSafe>();
    auto Rear=MakeShared<FCarTireControls,ESPMode::ThreadSafe>();
    FCarSoundGenerator Motor(Engine,48000);
    FCarTireGenerator A(Front,true,48000),B(Rear,false,48000);
    for (int32 N=0; N<FrameCount; ++N) {
        FMemory::Memcpy(Row,Input.GetData()+N*sizeof(Row),sizeof(Row));
        Engine->Rpm=Row[0]; Engine->Load=Row[1]; Engine->EngineGain=.58f;
        // Private, reproducible listening fixture. Normal film playback stays unchanged.
        if(NoteSweep) {
            Engine->Demand=Row[2];
            Engine->Shift=Row[3];
            Engine->MaxRev=Row[4];
        }
        // Legacy film tracks contain only one undirected slip value per axle.
        TireAudio::FLevels Levels;
        Levels.Pavement=Fixture?0.f:Row[2];
        Levels.Corner=Fixture?0.f:Row[3];
        Front->Frames.WriteAndSwap({Levels,.48f,.34f});
        Levels.Corner=Fixture?0.f:Row[4];
        Rear->Frames.WriteAndSwap({Levels,.34f,.48f});
        float E[400],F[800],R[800],Mix[1200];
        Motor.OnGenerateAudio(E,400); A.OnGenerateAudio(F,800); B.OnGenerateAudio(R,800);
        for (int32 I=0;I<400;++I) {
            Mix[I*3]=E[I];
            Mix[I*3+1]=F[I*2]+R[I*2];
            Mix[I*3+2]=F[I*2+1]+R[I*2+1];
        }
        Output->Serialize(Mix,sizeof(Mix));
    }
    return Output->Close();
}
