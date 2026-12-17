// Standalone characterization tests for the wheel models. No engine headers.
#include "../unreal/CarSim/Source/CarSim/WheelBrakes.h"
#include "../unreal/CarSim/Source/CarSim/WheelDrive.h"
#include "../unreal/CarSim/Source/CarSim/RallyTires.h"
#include <cassert>

static bool Near(float A,float B) { return std::abs(A-B)<1.e-5f; }

static void Braking()
{
    using namespace WheelBrakes;
    assert(WheelMath::Ramp(2,2,2)==1 && WheelMath::Ramp(2,2,1)==0);
    assert(WheelMath::Follow(2,5,0,0)==2 && WheelMath::Follow(2,5,0,1)==5);
    assert(FModulator::RecoveryDelta(300,.1f,0,10,0,0)==0);
    FRearContact Invalid{3};
    assert(Invalid.SpinUp(10,1,0,.01f,20)==0);
    assert(Invalid.Integrate(50,.01f,0,false,0)==3);
    assert(Transfer(0,0,100,100,1,40,30)==0);
    assert(Transfer(75,25,100,100,1,40,30)==30);
    assert(Transfer(75,25,100,100,1,20,30)==20);
    assert(Transfer(25,75,100,100,1,40,30)==0);
    assert(Assist(.8f,.6f,0,900)==.8f);
    assert(Assist(.8f,.6f,-.5f,900)==0);
    assert(Assist(.8f,.6f,0,500)==0);
    FModulator Left,Right;
    assert(!Left.Begin(true,1,false,true,149.f,10,0));
    assert(Left.Begin(true,1,false,true,150.f,10,0));
    assert(!Left.Release(true,200,-30,.15f)); // at threshold
    assert(!Left.Release(false,200,-31,.15f));
    assert(Left.Release(true,200,-31,.15f));
    assert(Left.Hold==.065f && Right.Hold==0);
    assert(Near(Left.Ease(100,50,.01f),94));
    assert(Near(Left.Hold,.055f));
    assert(Left.Ease(100,150,.1f)==100 && Left.Hold==0);
    assert(Left.Release(true,-200,31,.15f));
    assert(!Left.Begin(true,1,false,false,200,10,0) && Left.Hold==0);
    assert(!Left.Begin(false,1,false,true,200,10,0));
    assert(!Left.Begin(true,1,true,true,200,10,0));
    assert(!Left.Begin(true,1,false,true,200,10,-10));
    for(float Direction : {-1.f,1.f}) {
        assert(Near(FModulator::RecoveryDelta(Direction*300,.1f,30,4,Direction*8,Direction*6),Direction*3));
        assert(Near(FModulator::RecoveryDelta(Direction*300,.1f,30,1,Direction*4,Direction*3),Direction*2));
        FRearContact Hub{Direction*4,60,0,false,true};
        assert(Hub.Integrate(0,.1f,1,false,0)==0);
        Hub.Brake=0;
        assert(Hub.Integrate(Direction*60,.1f,1,true,Direction*7)==Direction*7);
        assert(Hub.Integrate(Direction*60,.1f,1,false,0)==Direction*10);
        Hub.EngineBrake=true;
        Hub.Drive=Direction*5;
        Hub.Brake=10;
        assert(Hub.SpinUp(30,2,30,.1f,Direction*300)==15 && Hub.Brake==0);
    }
}

static void Power()
{
    using namespace WheelDrive;
    FTurbo Turbo;
    assert(Turbo.Step(2600,1,true,false,.1f)==1 && Turbo.Boost==0);
    assert(Near(Turbo.Step(5200,1,true,true,.1f),.58f) && Turbo.Boost==0);
    const float Expected=1.f-std::exp(-1.f);
    assert(Near(Turbo.Step(5200,1,true,false,.085f),1.f-.42f*(1.f-Expected)));
    assert(Near(Turbo.Boost,Expected));
    Turbo.Step(0,0,true,false,.1f);
    assert(Near(Turbo.Boost,Expected*std::exp(-.1f)));
    Turbo.Step(0,1,true,false,.1f);
    assert(Turbo.LiftTime==0);
    FTurbo Legacy;
    Legacy.Step(5200,0,false,false,.12f);
    assert(Near(Legacy.Boost,.75f*Expected));
    assert(AvailableDrive(5,-3)==4 && AvailableDrive(0,20)==0);
    FCorner C;
    C.Update(50,50,0,1700,1,.25f);
    assert(C.Response==0 && C.Slow==1 && Near(C.DriveCap,1.065f));
    assert(Near(C.Limit(1,10,20,0,2),1.065f*10*2*.97f));
    assert(Near(C.Limit(3,10,20,0,2),20*2*.97f));
    C.Update(80,20,0,1700,2,.25f);
    assert(C.Response==1 && Near(C.DriveCap,1.315f));
    C.Update(20,80,.35f,1700,2,.25f);
    assert(C.Response==0 && C.Slow==0);
    const float FrontHeavy[4]={65,65,35,35},RearHeavy[4]={35,35,65,65},LeftHeavy[4]={90,10,90,10};
    assert(CouplingTarget(FrontHeavy,true)==0 && CouplingTarget(RearHeavy,true)==0);
    assert(CouplingTarget(LeftHeavy,true)==1 && CouplingTarget(LeftHeavy,false)==0);
    assert(Pivot(false,true,1,false,.9f,.9f,11,.1f));
    assert(!Pivot(false,true,1,false,.7f,.7f,22,.98f));
    assert(Pivot(true,true,1,false,.7f,.7f,22,.98f));
    assert(!Pivot(true,true,1,true,1,1,10,0));
    assert(PadLock(24,-1,1)==1 && PadLock(40,1,1)==0);
    assert(Slide(.9f,0,0,true,.1f)<Slide(.9f,0,0,false,.1f));
    assert(Slide(.0001f,0,0,false,.1f)==0);
}

static void LooseSurfaces()
{
    using namespace RallyTires;
    for(float Speed : {-2200.f,2200.f}) {
        float Grip=1,Response=1;
        WetContact(false,1,Speed,Grip,Response);
        assert(Near(Grip,.57f) && Near(Response,.77f));
        Grip=Response=1;
        WetContact(true,1,Speed,Grip,Response);
        assert(Near(Grip,.16f) && Near(Response,.28f));
    }
    auto Sport=FBalance::From(6,0,.6f,true,0,1);
    assert(Sport.Bias==.6f && Sport.PowerBias==.6f && Sport.Recovery==0);
    assert(FBalance::From(-6,0,.6f,true,1,1).Bias==0);
    assert(FBalance::From(0,8,0,false,0,1).Unwind==0);
    assert(FBalance::From(0,8,1,false,0,1).Unwind==1);
    float Front=1,FrontResponse=1,Rear=1,RearResponse=1;
    Sport.Apply(true,true,Front,FrontResponse);
    Sport.Apply(false,true,Rear,RearResponse);
    assert(Near(Front,1.222f) && Near(FrontResponse,1.2f));
    assert(Near(Rear,1.072f) && Near(RearResponse,.514f));
    FTread T;
    T.Update(false,false,1,1,.1f);
    assert(T.Lock==0);
    T.Update(true,false,0,1,.045f);
    assert(Near(T.Lock,1.f-std::exp(-1.f)));
    float Curve=1,Stiffness=1;
    T.Apply(true,0,Curve,Stiffness);
    assert(Near(Curve,1.f-.94f*T.Lock) && Stiffness==Curve);
    T.Update(false,true,1,0,.075f);
    assert(Near(T.Lock,(1.f-std::exp(-1.f))*std::exp(-1.f)));
}

int main()
{
    Braking();
    Power();
    LooseSurfaces();
}
