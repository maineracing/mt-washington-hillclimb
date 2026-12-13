#include "CarDrivingAudio.h"
#include "CarHillFilm.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DSP/Filter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include <atomic>

// The game thread publishes targets. Only the mixer owns oscillators and filters.
struct FCarAudioControls
{
    std::atomic<float> Rpm{900}, Load{0}, EngineGain{0}, Impact{0};
};

struct FCarTireControls
{
    std::atomic<float> Slip{0}, Road{0}, Gravel{0}, LeftGain{0}, RightGain{0};
};

namespace
{
constexpr int32 TableSize = 2048;

class FCarSoundGenerator final : public ISoundGenerator
{
public:
    FCarSoundGenerator(TSharedRef<FCarAudioControls, ESPMode::ThreadSafe> InControls, float SampleRate)
        : Controls(MoveTemp(InControls)), Dt(1.f / SampleRate)
    {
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

            EnginePhase = FMath::Frac(EnginePhase + Dt * Rpm / 120.f * (1.f + .018f * LowNoise));
            const float Pulse = Lookup(Exhaust, EnginePhase);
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
            const float Air = .018f*Spool*Spool*Lookup(Sine, TurboPhase) + .36f*LiftAir*BandNoise;
            const float Engine = Gain * ((.26f+.38f*Load)*Pulse + (.24f+.64f*Load)*ExhaustNote
                + (.04f+.92f*Load)*IntakeNote + Air);

            Thump *= ThumpDecay;
            Attack *= AttackDecay;
            ThumpPhase = FMath::Frac(ThumpPhase + Dt * (52.f + 38.f * Thump));
            const float Knock = (Thump - Attack) * (.31f * Lookup(Sine, ThumpPhase) + .42f * TreadNoise);
            const float Mix = Engine + Knock;
            Out[I] = FMath::Clamp(1.8f * Mix, -.98f, .98f);
        }
        return Count;
    }

private:
    static float Lookup(const float* Table, float Phase)
    {
        const float Position = Phase * TableSize;
        const int32 Index = int32(Position);
        return FMath::Lerp(Table[Index], Table[Index + 1], Position - Index);
    }

    TSharedRef<FCarAudioControls, ESPMode::ThreadSafe> Controls;
    const float Dt;
    float Exhaust[TableSize + 1], Sine[TableSize + 1];
    Audio::FBiquadFilter ExhaustBody, IntakeBody;
    float Response, SpoolResponse, RoadFilter, TreadFilter, ThumpDecay, AttackDecay;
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
        : Controls(MoveTemp(InControls)), Dt(1.f / Rate), bFrontAxle(bFront), Random(bFront ? 31337u : 71317u)
    {
        Smooth = 1.f - FMath::Exp(-Dt / .035f);
        RoadFilter = 1.f - FMath::Exp(-2.f * PI * 270.f * Dt);
        TireFilter = 1.f - FMath::Exp(-2.f * PI * (bFront ? 2500.f : 1400.f) * Dt);
        FlutterFilter = 1.f - FMath::Exp(-2.f * PI * 29.f * Dt);
        StoneDecay = FMath::Exp(-Dt/.0032f);
    }
    virtual int32 GetNumChannels() const override { return 2; }
    virtual int32 OnGenerateAudio(float* Out, int32 Count) override
    {
        const float TargetSlip = Controls->Slip.load(std::memory_order_relaxed);
        const float TargetRoad = Controls->Road.load(std::memory_order_relaxed);
        const float TargetGravel = Controls->Gravel.load(std::memory_order_relaxed);
        const float TargetLeft = Controls->LeftGain.load(std::memory_order_relaxed);
        const float TargetRight = Controls->RightGain.load(std::memory_order_relaxed);
        for (int32 I = 0; I + 1 < Count; I += 2)
        {
            Slip += Smooth * (TargetSlip - Slip);
            Road += Smooth * (TargetRoad - Road);
            Gravel += Smooth * (TargetGravel - Gravel);
            LeftGain += Smooth * (TargetLeft - LeftGain);
            RightGain += Smooth * (TargetRight - RightGain);
            Random = 1664525u * Random + 1013904223u;
            const float Noise = float(Random >> 8) / 8388608.f - 1.f;
            Low += RoadFilter * (Noise - Low);
            Tread += TireFilter * (Noise - Tread);
            const float Grain = Tread - Low;
            Flutter += FlutterFilter * (Noise - Flutter);
            const float Pitch = bFrontAxle ? 950.f + 305.f*Slip : 475.f + 155.f*Slip;
            Phase = FMath::Frac(Phase + Dt * (Pitch*(1.f + .72f*Flutter) + 85.f*Grain));
            float Tone, Cosine;
            FMath::SinCos(&Tone, &Cosine, 2.f*PI*Phase);
            // A light scrub is mostly tread noise. The rubber starts to sing
            // with sustained slip on pavement, higher at the front axle.
            const float Squeal = Slip*Slip*(1.f-Gravel)*Tone*(.105f + (bFrontAxle ? .035f : .070f)*Cosine);
            Stone *= StoneDecay;
            if (Noise > 1.f - 2.f*Dt*(22.f + 230.f*Road))
                Stone = .55f + .45f*FMath::Abs(Grain);
            const float Crunch = Gravel * (Road + .55f*Slip) * (.25f*Grain + Stone*(Noise-Tread)*.68f);
            const float Sample = 1.35f * (Road*(.34f*Low + .10f*Grain) + Slip*.25f*Grain + Squeal + Crunch);
            Out[I] = LeftGain * Sample;
            Out[I+1] = RightGain * Sample;
        }
        if (Count % 2) Out[Count-1] = 0;
        return Count;
    }
private:
    TSharedRef<FCarTireControls, ESPMode::ThreadSafe> Controls;
    float Dt, Smooth, RoadFilter, TireFilter, FlutterFilter, StoneDecay;
    bool bFrontAxle;
    uint32 Random;
    float Slip = 0, Road = 0, Gravel = 0, LeftGain = 0, RightGain = 0, Phase = 0, Low = 0, Tread = 0;
    float Flutter = 0, Stone = 0;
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

void UCarAxleAudio::SetInputs(float Slip, float Rolling, float Gravel, float Gain, const FVector& ListenerPosition,
    const FVector& ListenerFront, const FVector& ListenerRight)
{
    const FVector Offset = GetComponentLocation() - ListenerPosition;
    const float Distance = Offset.Size();
    const FVector Direction = Distance > SMALL_NUMBER ? Offset / Distance : FVector::ZeroVector;
    const float Pan = FMath::Clamp(float(Direction.Dot(ListenerRight)), -1.f, 1.f);
    const float Behind = FMath::Max(0.f, -float(Direction.Dot(ListenerFront)));
    const float Level = Gain * (1.f - .18f * Behind) / (1.f + .0003f * Distance);
    Controls->Slip.store(Slip, std::memory_order_relaxed);
    Controls->Road.store(Rolling, std::memory_order_relaxed);
    Controls->Gravel.store(Gravel, std::memory_order_relaxed);
    Controls->LeftGain.store(Level * FMath::Sqrt(.5f * (1.f - Pan)), std::memory_order_relaxed);
    Controls->RightGain.store(Level * FMath::Sqrt(.5f * (1.f + Pan)), std::memory_order_relaxed);
}

void UCarDrivingAudio::StartVehicleAudio(const UChaosWheeledVehicleMovementComponent& Movement)
{
    auto* Mesh = CastChecked<USkeletalMeshComponent>(GetAttachParent());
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

void UCarDrivingAudio::UpdateVehicle(UChaosWheeledVehicleMovementComponent& Movement, bool bGarage, float Delta, float EngineGain, float TireGain, const FVector2f& AxleScrub)
{
    const float Speed = Movement.GetOwner()->GetVelocity().Size2D(); // cm/s, including reverse and sideways motion
    int32 Contacts[2] = {};
    int32 GravelContacts[2] = {};
    static const FName LooseGravel(TEXT("PM_LooseGravel"));
    static const FName OffRoad(TEXT("PM_OffRoad"));
    for (int32 I = 0; I < FMath::Min(Movement.Wheels.Num(), 4); ++I)
    {
        const FWheelStatus& Wheel = Movement.GetWheelState(I);
        const float Length = Wheel.bInContact ? Wheel.NormalizedSuspensionLength : 1.f;
        if (Wheel.bIsValid && Wheel.bInContact)
        {
            const int32 Axle = I / 2; // Vehicle wheel order is FL, FR, RL, RR.
            ++Contacts[Axle];
            if (const auto* Surface = Wheel.PhysMaterial.Get(); Surface && (Surface->GetFName()==LooseGravel || Surface->GetFName()==OffRoad))
                ++GravelContacts[Axle];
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
        const float Rolling = .5f * Contacts[Axle] * FMath::Clamp(Speed / 2400.f, 0.f, 1.f);
        const float Gravel = Contacts[Axle] ? float(GravelContacts[Axle])/Contacts[Axle] : 0.f;
        Axles[Axle]->SetInputs(bGarage || !Contacts[Axle] ? 0.f : AxleScrub[Axle], bGarage ? 0.f : Rolling, Gravel, TireGain,
            ListenerPosition, ListenerFront, ListenerRight);
    }
    Controls->Rpm.store(FMath::Clamp(Movement.GetEngineRotationSpeed(), float(Movement.EngineSetup.EngineIdleRPM),
        float(Movement.EngineSetup.MaxRPM)), std::memory_order_relaxed);
    Controls->EngineGain.store(EngineGain * (bGarage ? .6f : 1.f), std::memory_order_relaxed);
    const auto& Output = Movement.PhysicsVehicleOutput();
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
    TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*(Directory/TEXT("stems.f32"))));
    if (!Output) return false;
    auto Engine=MakeShared<FCarAudioControls,ESPMode::ThreadSafe>();
    auto Front=MakeShared<FCarTireControls,ESPMode::ThreadSafe>();
    auto Rear=MakeShared<FCarTireControls,ESPMode::ThreadSafe>();
    FCarSoundGenerator Motor(Engine,48000);
    FCarTireGenerator A(Front,true,48000),B(Rear,false,48000);
    Front->LeftGain=Rear->RightGain=.48f;
    Front->RightGain=Rear->LeftGain=.34f;
    const float* Row=reinterpret_cast<const float*>(Input.GetData());
    for (int32 N=0;N<int32(Input.Num()/(5*sizeof(float)));++N,Row+=5) {
        Engine->Rpm=Row[0]; Engine->Load=Row[1]; Engine->EngineGain=.58f;
        Front->Road=Row[2]; Rear->Road=Row[2];
        Front->Slip=Row[3]; Rear->Slip=Row[4];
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
