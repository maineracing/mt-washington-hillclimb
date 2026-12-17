#pragma once

#include "TireResponse.h"
#include "CarSoundBounds.h"
#include <cstdint>

// Audio only. Speeds are signed m/s in the steered wheel frame, load is in N.
namespace TireAudio
{
    enum class ESurface { Pavement, Gravel, Dirt, Snow };

    struct FContact
    {
        float Load, Tread, Slip, Side, AngleDeg;
        bool Braking;
        ESurface Surface=ESurface::Pavement;
        float Ice=0; // Winter pool coverage at the contact, 0..1.
    };

    struct FLoose
    {
        float Roll=0, Spray=0, Scrape=0;
    };

    struct FLevels
    {
        float Corner=0, Spin=0, Brake=0, Lock=0, Pavement=0;
        FLoose Gravel, Dirt, Snow;
        float Ice=0;

        // Add the two wheel contacts separately. Only paved contacts can
        // excite the axle's rubber squeal, even on a split surface.
        void Add(const FContact& C)
        {
            using TireResponse::Ramp;
            if (C.Load<=100.f) return;
            const float Side=std::abs(C.Side);
            const float Angle=std::abs(C.AngleDeg);
            const float Weight=.65f*Ramp(100,1200,C.Load)+.35f*Ramp(100,3500,C.Load);

            // Chaos slip = tread - road. Resolve direction before combining
            // wheels, including reverse and a spinning tire at standstill.
            const float Road=C.Tread-C.Slip;
            const float Speed=std::abs(Road);
            const float Excess=Speed<.25f ? std::abs(C.Tread) : (Road<0 ? -C.Slip : C.Slip);
            const float Ratio=Excess/std::max(2.f,Speed);
            const float Power=Ramp(.35f,2.2f,Excess)*(.4f*Ramp(.035f,.19f,Ratio)+.6f*Ramp(.12f,.85f,Ratio));
            if (C.Surface!=ESurface::Pavement) {
                // Two half-axle contributions keep both materials audible at a seam.
                // Rotating tread throws material. A slowing tread pushes it ahead.
                const float Travel=std::hypot(Speed,Side);
                const float Roll=.7f*std::clamp((Travel-.1f)/24.f,0.f,1.f)+.3f*Ramp(.1f,6.f,Travel);
                const float Slide=.36f*Ramp(.2f,2.6f,Side)+.64f*Ramp(.9f,9.f,Side);
                const float Plow=Ramp(.25f,2.5f,-Excess)*(.4f*Ramp(.02f,.25f,-Ratio)+.6f*Ramp(.16f,1.f,-Ratio))
                    *(.5f+.5f*Ramp(1.f,16.f,Speed));
                const float Cover=C.Surface==ESurface::Snow ? C.Ice : 0.f;
                // Scale loose material noise power with load. Using load as
                // amplitude made a lightly loaded rear lock almost disappear.
                const float Amplitude=.5f*std::sqrt(Weight);
                const float Share=Amplitude*(1.f-Cover);
                FLoose& Ground=C.Surface==ESurface::Gravel ? Gravel : C.Surface==ESurface::Dirt ? Dirt : Snow;
                Ground.Roll+=Share*Roll;
                Ground.Spray+=Share*std::max(Power,.72f*Slide);
                Ground.Scrape+=Share*std::max(Plow,.63f*Slide);
                Ice+=Amplitude*Cover*(Roll+.65f*std::max({Power,Plow,Slide}));
                return;
            }

            // Require actual sideways motion even at high steering angles.
            const float Lateral=Ramp(.22f,1.45f,Side)*(.26f*Ramp(1.2f,4.5f,Angle)
                + .74f*Ramp(2.5f,7.f,Angle)*Ramp(1.f,5.6f,Side));
            Corner=std::max(Corner,Weight*Lateral);
            Spin=std::max(Spin,Weight*Power);
            if (!C.Braking || Ratio>=0) return;

            // A fast car can lose several m/s at the tread while still rolling.
            // Reserve the lower, rougher voice for a near-stationary tread.
            const float Drag=Weight*Ramp(.4f,2.5f,-Excess)*(.55f+.45f*Ramp(1.f,20.f,Speed));
            Brake=std::max(Brake,Drag*(.42f*Ramp(.035f,.20f,-Ratio)+.58f*Ramp(.15f,1.f,-Ratio)));
            Lock=std::max(Lock,Drag*Ramp(.55f,.98f,-Ratio));
        }
    };

    // One continuous voice per axle. Smooth in sample time so a brief loss of
    // grip speaks quickly, without restarting a waveform on each ABS cycle.
    class FVoice
    {
    public:
        FVoice(bool Front, float Rate)
            : Dt(1.f/CarSound::SampleRate(Rate)), BaseHz(Front ? 940.f : 475.f), Random(Front ? 31337u : 71317u)
        {
            RoadFilter=1.f-std::exp(-Tau*270.f*Dt);
            TireFilter=1.f-std::exp(-Tau*(Front ? 2500.f : 1400.f)*Dt);
            FlutterFilter=1.f-std::exp(-Tau*29.f*Dt);
            HushFilter=1.f-std::exp(-Tau*860.f*Dt);
            RumbleFilter=1.f-std::exp(-Tau*105.f*Dt);
            StoneDecay=std::exp(-Dt/.0027f);
            ClodDecay=std::exp(-Dt/.029f);
            PackDecay=std::exp(-Dt/.009f);
            Attack=1.f-std::exp(-Dt/.018f);
            Release=1.f-std::exp(-Dt/.065f);
            Smooth=1.f-std::exp(-Dt/.035f);
            // Broad tread resonance below the squeal, excited by surface noise.
            const float Radius=std::exp(-Tau*65.f*Dt);
            BodyA=2.f*Radius*std::cos(Tau*(Front ? 735.f : 410.f)*Dt);
            BodyB=Radius*Radius;
            Excitation=.5f*std::sqrt(1.f-BodyB);
        }

        float Next(const FLevels& Target)
        {
            Follow(Level.Corner,Target.Corner);
            Follow(Level.Spin,Target.Spin);
            Follow(Level.Brake,Target.Brake);
            Follow(Level.Lock,Target.Lock);
            Follow(Level.Gravel,Target.Gravel);
            Follow(Level.Dirt,Target.Dirt);
            Follow(Level.Snow,Target.Snow);
            Follow(Level.Ice,Target.Ice);
            Level.Pavement+=Smooth*(Target.Pavement-Level.Pavement);
            if (Level.Pavement<1.e-15f) Level.Pavement=0.f;

            Random=1664525u*Random+1013904223u;
            const float Noise=float(Random>>8)/8388608.f-1.f;
            Low+=RoadFilter*(Noise-Low);
            Tread+=TireFilter*(Noise-Tread);
            Flutter+=FlutterFilter*(Noise-Flutter);
            const float Grain=Tread-Low;
            const float Body=BodyA*Body1-BodyB*Body2+Excitation*(Noise-Noise2);
            Body2=Body1; Body1=Body;
            Noise2=Noise1; Noise1=Noise;
            const float Surface=Level.Pavement*(.34f*Low+.10f*Grain);
            const float Loose=LooseSound(Noise,Grain,Body);

            // Light scrub is broadband. A second, slightly detuned resonance
            // beats against the first as the slide builds. Spin lifts the pair.
            const float Slip=std::max({Level.Corner,Level.Spin,Level.Brake});
            const float Lock=Level.Lock;
            const float Pitch=BaseHz*(1.f+.28f*Slip+.16f*Level.Spin-.14f*Level.Brake);
            const float Main=Tone(Phase,Pitch*(1.f+.85f*Flutter)+90.f*Grain);
            const float Edge=Tone(EdgePhase,Pitch*(1.037f-.56f*Flutter)+135.f*Grain);
            const float Sing=Slip*Slip*(1.f-.75f*Lock)*(.092f*Main+.046f*Edge);
            const float Rub=Slip*(.16f*Grain+.087f*Body+.03f*Level.Spin*(Noise-Tread));

            // As the wheel stops turning, replace the clear note with a
            // coarser, lower howl that falls in pitch as the car slows.
            const float Howl=Tone(LockPhase,BaseHz*(.57f+.23f*Lock)*(1.f+1.6f*Flutter)+170.f*Grain);
            const float Skid=Lock*(.108f*Howl+.12f*Low+.04f*Body+.035f*(Noise-Tread));
            return 1.35f*(Surface+Rub+Sing+Skid+Loose);
        }

    private:
        void Follow(float& Value, float Target) const
        {
            Value+=(Target>Value ? Attack : Release)*(Target-Value);
            if (Value<1.e-15f) Value=0.f;
        }

        void Follow(FLoose& Value, const FLoose& Target) const
        {
            Follow(Value.Roll,Target.Roll);
            Follow(Value.Spray,Target.Spray);
            Follow(Value.Scrape,Target.Scrape);
        }

        // Randomly spaced impacts with material-specific decay. Keep the
        // event stream independent of the noise exciting each impact.
        float Burst(float& Envelope, float Decay, float Hz)
        {
            Events=1664525u*Events+1013904223u;
            const float Chance=float(Events>>8)/16777216.f;
            Envelope*=Decay;
            if (Envelope<1.e-15f) Envelope=0.f;
            if (Chance<Hz*Dt) Envelope=.4f+.6f*float(Events&255u)/255.f;
            return Envelope;
        }

        float LooseSound(float Noise, float Grain, float Body)
        {
            Hush+=HushFilter*(Noise-Hush);
            Rumble+=RumbleFilter*(Noise-Rumble);
            const float Mid=Hush-Low;

            // Hard gravel clicks against the wheel well. A spinning tire
            // scatters more stones while a locked one grinds along the road.
            const auto& G=Level.Gravel;
            const float Scatter=G.Roll+std::max(.78f*G.Spray,.39f*G.Scrape);
            const float Chips=Burst(Stone,StoneDecay,12.f+156.f*Scatter);
            const float Gravel=G.Roll*(.40f*Low+.18f*Grain)
                + Scatter*Chips*(.30f*(Noise-Tread)+.10f*Body)
                + G.Spray*.15f*Grain+G.Scrape*(.37f*Mid+.12f*Body+.14f*Low);

            // Loose soil breaks up in slower, heavier clumps. Bias a buried
            // tread toward low rumble and a spinning tread toward a dry rasp.
            const auto& D=Level.Dirt;
            const float Earth=D.Roll+.64f*D.Spray+.76f*D.Scrape;
            const float Clumps=Burst(Clod,ClodDecay,4.f+25.f*Earth);
            const float Dirt=Earth*(.38f*Low+.12f*Mid+Clumps*(.66f*Rumble+.16f*Mid))
                + D.Spray*.14f*Grain+D.Scrape*(.37f*Rumble+.044f*Body);

            // Packed snow compresses in muted bursts. Sliding adds a soft
            // brushing sound. Exposed ice leaves just a thin sliding hiss.
            const auto& S=Level.Snow;
            const float Powder=S.Roll+.5f*S.Spray+.68f*S.Scrape;
            const float Crunch=Burst(Pack,PackDecay,10.f+62.f*Powder);
            const float Snow=Powder*(.16f*Low+.09f*Mid+Crunch*(.35f*Mid+.07f*Grain))
                + S.Spray*.095f*(Tread-Hush)+S.Scrape*(.19f*Mid+.08f*Low);
            // Preserve quiet texture and round off rare coincident stone
            // impacts before summing the two axles with the engine.
            const float Mix=Gravel+Dirt+Snow+Level.Ice*(.036f*Mid+.023f*Grain);
            const float Peak=std::abs(Mix)-.25f;
            return Peak<=0 ? Mix : std::copysign(.25f+Peak/(1.f+4.f*Peak),Mix);
        }

        float Tone(float& Position, float Hz) const
        {
            Position+=Dt*Hz;
            Position-=std::floor(Position);
            return std::sin(Tau*Position);
        }

        static constexpr float Tau=6.28318530718f;
        const float Dt, BaseHz;
        std::uint32_t Random, Events=Random^0x937aba31u;
        float RoadFilter, TireFilter, FlutterFilter, HushFilter, RumbleFilter;
        float StoneDecay, ClodDecay, PackDecay, Attack, Release, Smooth;
        float BodyA, BodyB, Excitation;
        float Body1=0, Body2=0, Noise1=0, Noise2=0;
        FLevels Level;
        float Low=0, Tread=0, Flutter=0, Hush=0, Rumble=0;
        float Stone=0, Clod=0, Pack=0;
        float Phase=0, EdgePhase=0, LockPhase=0;
    };
}
