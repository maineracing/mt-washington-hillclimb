// Compile without Unreal to check contact thresholds and smoke timing.
#include "../unreal/CarSim/Source/CarSim/TireResponse.h"
#include <cassert>

using namespace TireResponse;

int main()
{
    auto Quiet=[](FOutput O) { return O.Rubber==0 && O.Smoke==0 && O.Dirt==0; };
    const FContact Burnout{3000,0,1.1f,0,0,true,false,false};
    const FContact Lock{3000,22,-21,0,0,false,true,false};
    const FContact Corner{3000,22,0,4,10,false,false,false};
    const FContact Dirt{3000,18,0,0,0,false,false,true};
    FResponse Tire;
    assert(Quiet(Tire.Update({3000,0,0,0,89,false,true,false},1)));
    assert(Quiet(Tire.Update({3000,30,-2,1,2,false,true,false},1)));
    assert(Quiet(Tire.Update({3000,30,1,2,4,true,false,false},1)));
    assert(Quiet(Tire.Update({3000,.5f,0,.4f,51,false,false,true},1)));
    assert(Quiet(Tire.Update({0,15,16,12,40,true,false,true},1)));
    assert(Quiet(Tire.Update({0,15,16,12,40,true,false,false},1)));

    const auto Scrub=Tire.Update(Corner,1);
    assert(Scrub.Rubber>0 && Scrub.Smoke==0 && Scrub.Dirt==0);
    const auto Pulse=Tire.Update(Lock,.03f);
    assert(Pulse.Rubber>Scrub.Rubber && Pulse.Smoke==0);
    const auto Held=Tire.Update(Lock,.5f);
    assert(Held.Smoke>0 && Held.Dirt==0);
    const auto Shoulder=Tire.Update(Dirt,.1f);
    assert(Shoulder.Rubber==0 && Shoulder.Smoke==0 && Shoulder.Dirt>0);
    assert(Tire.Update(Burnout,.05f).Smoke==0);
    const auto Spinning=Tire.Update(Burnout,1);
    assert(Spinning.Rubber>0 && Spinning.Smoke>0 && Spinning.Dirt==0);
    auto Inside=Burnout;
    Inside.Load=750;
    assert(Tire.Update(Inside,.1f).Rubber<Spinning.Rubber);
    for (int Rate:{30,60,120}) {
        FResponse Fresh;
        FOutput Last;
        for (int I=0; I<Rate; ++I) Last=Fresh.Update(Burnout,1.f/Rate);
        assert(std::abs(Last.Smoke-Spinning.Smoke)<.0001f);
    }
}
