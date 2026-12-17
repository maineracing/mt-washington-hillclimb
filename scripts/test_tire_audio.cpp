// Exercise the same per-contact mapping and mono axle renderer as Unreal.
#include "../unreal/CarSim/Source/CarSim/TireAudio.h"
#include "../unreal/CarSim/Source/CarSim/CarSoundBounds.h"
#include <cassert>

using namespace TireAudio;

static FLevels Contact(FContact Patch)
{
    FLevels Levels;
    Levels.Add(Patch);
    return Levels;
}

static FLevels Brake(float Ratio, float Speed=20.f)
{
    return Contact({3500,Speed*(1-Ratio),-Speed*Ratio,0,0,true});
}

static float Rms(FVoice& Voice, const FLevels& Levels, int Samples)
{
    double Sum=0;
    for (int I=0; I<Samples; ++I) {
        const float X=Voice.Next(Levels);
        assert(std::isfinite(X) && std::abs(X)<1.f);
        Sum+=X*X;
    }
    return float(std::sqrt(Sum/Samples));
}

static void CheckLooseSurfaces(bool Front, int Rate)
{
    auto Measure=[&](FContact Patch) {
        FVoice Voice(Front,float(Rate));
        auto Levels=Contact(Patch);
        Levels.Add(Patch);
        assert(Levels.Corner==0 && Levels.Spin==0 && Levels.Brake==0 && Levels.Lock==0);
        Rms(Voice,Levels,Rate/5);
        return Rms(Voice,Levels,Rate/2);
    };
    const auto Gravel=ESurface::Gravel, Dirt=ESurface::Dirt, Snow=ESurface::Snow;
    const float Earth=Measure({3500,14,0,0,0,false,Dirt});
    const float Packed=Measure({3500,14,0,0,0,false,Snow});
    const float Ice=Measure({3500,14,0,0,0,false,Snow,1.f});
    assert(Measure({3500,14,0,0,0,false,Gravel})>1.2f*Earth);
    assert(Earth>1.2f*Packed && Packed>2.f*Ice && Ice>0);
    auto Seam=Contact({3500,14,0,0,0,false,Gravel});
    Seam.Add({3500,14,0,0,0,false,Dirt});
    assert(Seam.Gravel.Roll==Seam.Dirt.Roll && Seam.Gravel.Roll>0 && Seam.Snow.Roll==0);
    auto Shore=Contact({3500,14,0,0,0,false,Snow,.5f});
    assert(Shore.Snow.Roll==Shore.Ice && Shore.Ice>0);

    for (auto Surface:{Gravel,Dirt,Snow}) {
        assert(Measure({0,0,-14,4,15,true,Surface})==0);
        assert(Measure({3500,0,0,0,0,true,Surface})==0);
        const float Roll=Measure({3500,14,0,0,0,false,Surface});
        assert(Measure({3500,4,0,0,0,false,Surface})<Roll);
        assert(Measure({750,14,0,0,0,false,Surface})<Roll);
        assert(Measure({3500,10,10,0,0,false,Surface})>0);
        const float Scrub=Measure({3500,14,1,2,8,false,Surface});
        assert(Scrub>Roll && Measure({3500,14,0,5,20,false,Surface})>Scrub);
        const float Partial=Measure({3500,10,-4,0,0,true,Surface});
        const float Locked=Measure({3500,0,-14,0,0,true,Surface});
        assert(Partial>Roll && Locked>Partial);
        assert(Measure({3500,0,14,0,0,true,Surface})==Locked);
        // The Dirt Pad rear load falls from about 1,800 to 710 N in grip_loose.
        // A locked tire should still stand out against its earlier rolling sound.
        assert(Measure({710,0,-14,0,0,true,Surface})>1.25f*Measure({1800,14,0,0,0,false,Surface}));
        assert(Measure({3500,28,14,0,0,false,Surface})>Measure({3500,18,4,0,0,false,Surface}));
        // Combined slip at high speed should stay within the mixer's headroom.
        assert(Measure({3500,64,32,12,21,false,Surface})>Roll);
    }
}

int main()
{
    float Frame[]={6500.f,.4f,.8f,8050.f,9500.f};
    assert(CarSound::ValidFrame(Frame,true) && !CarSound::ValidFrame(Frame));
    Frame[4]=20001.f;
    assert(!CarSound::ValidFrame(Frame,true));
    Frame[3]=Frame[4]=1.f;
    assert(CarSound::ValidFrame(Frame));
    Frame[2]=1.01f;
    assert(!CarSound::ValidFrame(Frame,true));
    Frame[2]=NAN;
    assert(!CarSound::ValidFrame(Frame,true));
    const auto Locked=Brake(1);
    assert(Locked.Lock==1 && Locked.Brake==1 && Locked.Spin==0);
    assert(Brake(1,-20).Lock==Locked.Lock);
    assert(Brake(.2f,-20).Brake==Brake(.2f).Brake);
    assert(Brake(.2f).Lock==0 && Brake(.7f).Lock>0 && Brake(.7f).Lock<1);
    assert(Brake(1,4).Lock<Locked.Lock && Brake(1,.2f).Brake==0);
    assert(Contact({3500,0,-20,0,0,false}).Brake==0);
    assert(Contact({750,0,-20,0,0,true}).Lock<Locked.Lock);

    const auto Spin=Contact({3500,40,20,0,0,false});
    assert(Spin.Spin==1 && Spin.Brake==0 && Spin.Lock==0);
    assert(Contact({3500,-40,-20,0,0,false}).Spin==Spin.Spin);
    assert(Contact({3500,8,8,0,0,false}).Spin>0);

    FLevels Quiet;
    Quiet.Add({3500,20,0,.1f,1,true}); // braking without slip
    Quiet.Add({3500,0,0,0,89,true});   // stopped with steering applied
    Quiet.Add({0,0,-20,5,15,true});    // unloaded
    FVoice Voice(true,48000);
    assert(Rms(Voice,Quiet,4800)==0);
    auto Split=Contact({3500,0,-20,5,15,true,ESurface::Gravel});
    assert(Split.Gravel.Scrape>0 && Split.Corner==0 && Split.Spin==0 && Split.Brake==0 && Split.Lock==0);
    Split.Add({3500,0,-20,0,0,true});
    assert(Split.Lock==Locked.Lock && Split.Gravel.Scrape>0);

    // At 20 m/s the old single slip control saturated below 20% braking slip.
    // Check the actual signal, excluding baseline rolling noise, on both axles.
    for (bool Front:{true,false}) for (int Rate:{44100,48000}) {
        CheckLooseSurfaces(Front,Rate);
        FVoice Axle(Front,float(Rate));
        float Previous=0;
        for (float Ratio:{.1f,.2f,.4f,.6f,.8f,1.f}) {
            const auto Levels=Brake(Ratio);
            Rms(Axle,Levels,Rate/5);
            const float Level=Rms(Axle,Levels,Rate/2);
            assert(Level>Previous*1.05f);
            Previous=Level;
        }
        Rms(Axle,{},Rate/3);
        assert(Rms(Axle,{},Rate/10)<Previous*.01f);

        Previous=0;
        for (float Side:{.8f,1.6f,3.f,5.f}) {
            const auto Levels=Contact({3500,20,0,Side,57.29578f*std::atan(Side/20),false});
            Rms(Axle,Levels,Rate/5);
            const float Level=Rms(Axle,Levels,Rate/2);
            assert(Level>Previous*1.3f);
            Previous=Level;
        }

        Previous=0;
        for (float Excess:{2.f,4.f,9.f,18.f}) {
            const auto Levels=Contact({3500,20+Excess,Excess,0,0,false});
            Rms(Axle,Levels,Rate/5);
            const float Level=Rms(Axle,Levels,Rate/2);
            assert(Level>Previous*1.2f);
            Previous=Level;
        }
    }
}
