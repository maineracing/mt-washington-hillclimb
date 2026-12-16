// Exercises the same circular profile and unilateral damper used by CarMovement.
#include "../unreal/CarSim/Source/CarSim/TireContact.h"
#include "../unreal/CarSim/Source/CarSim/CarJounceStop.h"
#include <cassert>

int main()
{
    using namespace TireContact;
    // kg cm/s² in the movement code. Convert back to N at the test boundary.
    assert(CarJounce::ExtraSpeed(-250.f)==0.f);
    assert(CarJounce::ExtraSpeed(175.f)==0.f);
    assert(CarJounce::ExtraSpeed(275.f)==80.f);
    assert(CarJounce::Deflection(5.f,5.f)==0.f);
    assert(CarJounce::Deflection(0.f,5.f)==2.5f);
    assert(CarJounce::Deflection(-1.f,5.f)==3.5f);
    for (int Hz : {120,240,480}) {
        CarJounce::FStop Stop;
        auto ForceN=[&](float Gap) {
            return Stop.Force(Gap,22.5f,50000.f,3400.f,1.f/Hz,true)*.01f;
        };
        assert(ForceN(6.f)==0.f && ForceN(5.f)==0.f);
        // Sweep through both knees and return to free travel. A closed
        // compression cycle must dissipate work, never generate it.
        float WorkJ=0.f, Gap=5.f;
        for (int I=1; I<=Hz/2; ++I) {
            const float Next=5.f-28.f*std::min(I,Hz/2-I)/Hz;
            const float Load=ForceN(Next);
            assert(Load>=0.f && std::isfinite(Load));
            WorkJ+=Load*(Gap-Next)*.01f;
            Gap=Next;
        }
        assert(WorkJ>0.f && ForceN(5.f)==0.f);
        // Finite support beyond full bump. No static damping or tensile stop.
        ForceN(0.f);
        assert(std::abs(ForceN(0.f)-5000.f)<.01f);
        ForceN(-1.f);
        assert(std::abs(ForceN(-1.f)-7000.f)<.01f);
        assert(ForceN(3.f)==0.f);
        Stop={};
        assert(Stop.Force(4.f,12.f,50000.f,3400.f,1.f/Hz,true)==0.f);
        // Starting against the stop supplies only its elastic reaction.
        assert(Stop.Force(0.f,22.5f,50000.f,3400.f,1.f/Hz,false)==500000.f);
        assert(ForceN(0.f)==5000.f);
        Stop={};
        assert(ForceN(0.f)>5000.f); // same travel after actual flight
    }
    constexpr float Radius=32.5f, Depth=45.f;
    const FRoad Flat{Depth,0.f,true};
    int Probes=0;
    auto Plane=[&](float) { ++Probes; return Flat; };
    assert(RollingDepth(Radius,{Depth,0.f,false},Plane)==Depth && Probes==0);
    assert(RollingDepth(Radius,Flat,Plane)==Depth && Probes==4);
    assert(RollingDepth(Radius,Flat,[](float){return FRoad{};})==Depth);
    Probes=0;
    auto Rough=[&](float X) {
        ++Probes;
        return FRoad{Depth-.6f*std::abs(X),0.f,true};
    };
    assert(RollingDepth(Radius,Flat,Rough)<Depth && Probes<=24);
    for (float Slope : {-.35f,-.05f,.05f,.35f}) {
        auto Grade=[&](float X) { return FRoad{Depth+Slope*X,Slope,true}; };
        const float Expected=Depth-Radius*(std::sqrt(1.f+Slope*Slope)-1.f);
        assert(std::abs(RollingDepth(Radius,Grade(0),Grade)-Expected)<.0001f);
    }

    // A sharp lip should contact the circular profile before the axle reaches it.
    // Sweep both directions, including points just outside the tire's reach.
    for (float Height : {2.5f,5.f,7.5f}) {
        for (int I=1; I<=240; ++I) {
            const float Gap=I*.1f;
            const float Expected=Depth-std::max(0.f,Height-ArcRise(Radius,Gap));
            for (float Sign : {-1.f,1.f}) {
                Probes=0;
                auto Step=[&](float X) {
                    ++Probes;
                    return FRoad{Depth-(Sign*X>=Gap ? Height : 0.f),0.f,true};
                };
                const float D=RollingDepth(Radius,Flat,Step);
                assert(std::abs(D-Expected)<.012f && Probes<=14);
                assert(D>=Depth-Height && D<=Depth);
            }
        }
    }

    // Native units are kg cm/s². One tenth of a newton is 10 in these units.
    for (float Hz : {30.f,120.f,240.f,480.f}) {
        for (float X : {0.f,.05f,1.f,6.f,12.f,20.f}) {
            for (float Previous : {0.f,1.f,6.f,12.f,20.f}) {
                constexpr float K=50000.f, C=3600.f;
                const float Safe=LimitRebound(X,Previous,K,C,1.f/Hz);
                const float Before=K*X+C*(X-Previous)*Hz;
                const float After=K*X+C*(X-Safe)*Hz;
                assert(std::abs(After-std::max(0.f,Before))<10.f);
                if (Before>0.f) assert(Safe==Previous);
            }
        }
    }
    assert(LimitRebound(1,3,50000,0,.01f)==3);
    assert(LimitRebound(1,3,50000,3600,0)==3);

    // Check the force Chaos will reconstruct. The same piston velocity must
    // give the same force across solver rates, including both valve knees.
    constexpr FLabDamper Current{};
    constexpr auto V1=FLabDamper::PreviousCurve(true);
    constexpr auto V2=FLabDamper::PreviousCurve(false);
    for (float Hz : {30.f,120.f,240.f,480.f}) {
        for (bool Front : {true,false}) {
            for (float Speed : {-2.f,-.8f,-.501f,-.5f,-.499f,-.2f,-.121f,-.12f,-.119f,0.f,.119f,.12f,.121f,.6f,2.f}) {
                constexpr float X=10.f,K=50000.f,C=3400.f;
                const float Previous=X-Speed*100.f/Hz;
                const float Input=Current.PreviousForStep(X,Previous,K,C,1.f/Hz,Front);
                const float Support=(K*X+C*(X-Input)*Hz)*.01f;
                const float Velocity=Speed > .12f ? .12f+(Speed-.12f)*(Front ? .68f : .15f)
                    : Speed < -.50f ? (Front ? -1.032f : -.88f)+(Speed+.50f)*.25f
                    : Speed < -.12f ? -.12f+(Speed+.12f)*(Front ? 2.4f : 2.f) : Speed;
                const float Expected=std::max(0.f,K*X*.01f+C*Velocity);
                assert(std::abs(Support-Expected)<.1f);
                if (std::abs(Speed)<.12f) assert(Input==Previous);
                // A passive damper always opposes the relative motion.
                assert((X-Input)*(X-Previous)>=0.f);
            }
        }
    }
    assert(Current.PreviousForStep(0,2,50000,3400,.01f,false)==0);
    assert(Current.PreviousForStep(3,1,50000,0,.01f,true)==1);
    assert(Current.PreviousForStep(1,3,50000,3400,0,false)==3);

    // Lightly loaded rebound, as the front wheel follows a falling road.
    // At 4.8 cm the spring supplies 2400 N. With 3400 N s/m damping,
    // relief starts at 900/3400 m/s and leaves 526.2 N at 0.60 m/s.
    for (float Hz : {30.f,120.f,240.f,480.f}) {
        auto Support=[&](float X, float Speed, bool Front, const FLabDamper& Curve) {
            constexpr float K=50000.f, C=3400.f;
            const float Last=X+Speed*100.f/Hz;
            const float Input=Curve.PreviousForStep(X,Last,K,C,1.f/Hz,Front);
            return (K*X+C*(X-Input)*Hz)*.01f;
        };
        assert(std::abs(Support(4.8f,.6f,true,Current)-526.2f)<.1f);
        assert(std::abs(Support(4.8f,.6f,true,V2)-408.f)<.1f);
        assert(std::abs(Support(4.8f,.6f,true,V1))<.1f);
        assert(std::abs(Support(4.8f,.6f,false,Current))<.1f);
        assert(std::abs(Support(4.8f,1.5f,true,Current))<.1f); // can still unload
        assert(Support(10.f,.4f,true,Current)<Support(10.f,.4f,true,V2));
        for (float Speed : {-.6f,.1f,.4f,.6f,1.2f}) {
            float Last=-.1f;
            for (int I=0; I<=200; ++I) {
                const float X=I*.05f;
                const float F=Support(X,Speed,true,Current);
                assert(F>=-.1f && F>=Last-.1f);
                if (std::abs(Speed)<=.12f)
                    assert(std::abs(F-Support(X,Speed,true,V2))<.1f);
                if (Speed>=0.f)
                    assert(std::abs(Support(X,Speed,false,Current)-Support(X,Speed,false,V2))<.1f);
                Last=F;
            }
        }
    }
}
