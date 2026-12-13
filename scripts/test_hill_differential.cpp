// Standalone tests of the same allocation function used by the physics thread.
#include "../unreal/CarSim/Source/CarSim/HillDifferential.h"
#include <cassert>
#include <cmath>
#include <random>

using namespace HillDifferential;

int main()
{
    const FDrive Clearance{{100,600},{400,400}};
    const auto Fixed=Allocate(Clearance,600,600,0,0,0);
    assert(Fixed.Front.Left==100 && Fixed.Front.Right==300 && Fixed.Rear.Total()==600);
    const auto Axles=Allocate(Clearance,600,600,125,100,0);
    assert(Axles.Front.Left==100 && Axles.Front.Right==425 && Axles.Rear.Total()==600);
    const auto Active=Allocate(Clearance,600,600,125,100,60);
    assert(Active.Front.Total()==525 && Active.Rear.Left==330 && Active.Rear.Right==330);
    const auto NoTC=Allocate(Clearance,600,600,125,100,60,0.f);
    assert(NoTC.Front.Left==115 && NoTC.Front.Right==425 && NoTC.Rear.Total()==660);
    const auto NoRear=Allocate({{600,600},{0,0}},600,600,100,100,150);
    assert(NoRear.Front.Total()==750 && NoRear.Rear.Total()==0);

    std::mt19937 Seed(2026);
    std::uniform_real_distribution<float> Random(0,4000);
    for (int I=0; I<100000; ++I) {
        const float F=Random(Seed), R=Random(Seed), A=Random(Seed), B=Random(Seed), C=Random(Seed);
        const FDrive Max{{Random(Seed),Random(Seed)},{Random(Seed),Random(Seed)}};
        const auto Out=Allocate(Max,F,R,A,B,C);
        const auto Mirror=Allocate({{Max.Front.Right,Max.Front.Left},{Max.Rear.Right,Max.Rear.Left}},F,R,A,B,C);
        constexpr float Tol=.002f;
        auto Check=[&](FAxle Drive, FAxle Flipped, FAxle Limit, float Demand, float Lock) {
            assert(Drive.Left==Flipped.Right && Drive.Right==Flipped.Left);
            assert(Drive.Left>=0 && Drive.Left<=Limit.Left && Drive.Right>=0 && Drive.Right<=Limit.Right);
            assert(Drive.Left+Tol>=std::min(Demand*.5f,Limit.Left));
            assert(Drive.Right+Tol>=std::min(Demand*.5f,Limit.Right));
            assert(Drive.Total()<=Demand+C+Tol);
            assert(std::max(Drive.Left,Drive.Right)<=(Demand+C)*.5f+Lock+Tol);
        };
        Check(Out.Front,Mirror.Front,Max.Front,F,A);
        Check(Out.Rear,Mirror.Rear,Max.Rear,R,B);
        assert(Out.Front.Total()+Out.Rear.Total()<=F+R+Tol);
        const auto Off=Allocate(Max,F,R,A,B,C,0.f);
        const auto NoCenter=Allocate(Max,F,R,A,B,0.f,0.f);
        assert(std::abs(NoCenter.Front.Total()-F)<Tol && std::abs(NoCenter.Rear.Total()-R)<Tol);
        assert(std::abs(Off.Front.Total()-F)<=C+Tol && std::abs(Off.Rear.Total()-R)<=C+Tol);
        const auto Partial=Allocate(Max,F,R,A,B,C,.4f);
        const float Accepted=Out.Front.Total()+Out.Rear.Total();
        assert(std::abs(Off.Front.Total()+Off.Rear.Total()-(F+R))<Tol);
        assert(std::abs(Partial.Front.Total()+Partial.Rear.Total()-(.4f*Accepted+.6f*(F+R)))<Tol);
        assert(Off.Front.Left>=Out.Front.Left && Off.Front.Right>=Out.Front.Right);
        assert(Off.Rear.Left>=Out.Rear.Left && Off.Rear.Right>=Out.Rear.Right);
    }
}
