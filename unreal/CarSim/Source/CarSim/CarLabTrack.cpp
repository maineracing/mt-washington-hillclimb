#include "CarLab.h"
#include "CarVenues.h"
#include "MiniRallyRoad.h"
#include "Components/SplineComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

ACarLabTrack::ACarLabTrack(){
    Route=CreateDefaultSubobject<USplineComponent>(TEXT("Route"));SetRootComponent(Route);
    Route->SetClosedLoop(true);Route->SetDrawDebug(false);
}
void ACarPawn::UpdateTrackDriver(float Delta){
    if(!bOnCircuit||!LabTrack||bSetupOpen)return;
    USplineComponent* S=CircuitRoute();const float Length=S->GetSplineLength();if(Length<100)return;
    FVector P=GetActorLocation();float Key=S->FindInputKeyClosestToWorldLocation(P);
    float Distance=S->GetDistanceAlongSplineAtSplineInputKey(Key);
    if(OnRally() && Distance>Length-75 && GetVelocity().Size2D()<30)Distance=0;
    FVector Nearest=S->GetLocationAtDistanceAlongSpline(Distance,ESplineCoordinateSpace::World);
    CrossTrackErrorM=FVector::Dist2D(P,Nearest)/100;TrackProgress=Distance/Length;
    if(OnRally() && (CrossTrackErrorM>35.f || P.Z<Nearest.Z-1200)){RecoverRally();return;}
    if(OnRally() && MiniRallyRoad)MiniRallyRoad->Drive(*this);
    if(!Tour.Active && !SpringComparison.Active && !Study.Active())UpdateGhostLap(Delta,Distance,Length,Nearest);
    CurrentLapTime+=Delta;
    if(bTrackDistanceValid){
        const float HalfWidth=FCarVenueRegistry::Get().Base(OnRally()?ECarRouteSource::Rally:ECarRouteSource::Circuit).TimingHalfWidthM;
        float Difference=Distance-LastTrackDistance;
        const bool CrossedStart=Difference<-Length*.5f;
        if(CrossedStart)Difference+=Length;else if(Difference>Length*.5f)Difference-=Length;
        if(CrossTrackErrorM<HalfWidth&&Difference>0&&Difference<1000)DistanceThisLap+=Difference;
        if(CrossedStart&&DistanceThisLap>Length*.9f&&CrossTrackErrorM<HalfWidth){
            ++CompletedLaps;LastLapTime=CurrentLapTime;BestLapTime=BestLapTime>0?FMath::Min(BestLapTime,LastLapTime):LastLapTime;
            CurrentLapTime=0;DistanceThisLap=0;
        }
    }
    LastTrackDistance=Distance;bTrackDistanceValid=true;
    if(!IsAIDriving())return;
    if(CircuitDriver==ECarCircuitDriver::Limit){UpdateLimitDriver(Delta,Distance,Nearest);return;}
    const float Speed=FMath::Max(0.f,Movement()->GetForwardSpeed()/100);
    const float LookAhead=FMath::Clamp(600+Speed*75,600.f,1800.f);
    auto Wrap=[&](float D){return FMath::Fmod(D+Length,Length);};
    FVector Target=S->GetLocationAtDistanceAlongSpline(Wrap(Distance+LookAhead),ESplineCoordinateSpace::World);
    FVector Local=GetActorTransform().InverseTransformPosition(Target)/100;
    const float L2=FMath::Max(1.f,float(Local.SizeSquared2D()));
    float WheelAngle=FMath::RadiansToDegrees(FMath::Atan2(2*2.675f*float(Local.Y),L2));
    float SteeringScale=Movement()->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(Speed*2.23694f);
    float Command=FMath::Clamp(WheelAngle/FMath::Max(1.f,MaxSteeringDeg*SteeringScale),-1.f,1.f);
    if(OnRally())Command=FMath::Sign(Command)*FMath::Sqrt(FMath::Abs(Command));
    FVector D0=S->GetDirectionAtDistanceAlongSpline(Wrap(Distance+1000),ESplineCoordinateSpace::World);
    FVector D1=S->GetDirectionAtDistanceAlongSpline(Wrap(Distance+4000),ESplineCoordinateSpace::World);
    const float Bend=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(D0,D1),-1.,1.)));
    TargetSpeedKmh=Bend>4?LabTrack->CornerSpeedKmh:LabTrack->StraightSpeedKmh;
    // The Lab tires have much less loose-surface grip. Leave room to
    // brake downhill without saturating the outside tires in the hairpins.
    if(OnRally() && !UsesRaceCar())TargetSpeedKmh=FMath::Min(TargetSpeedKmh,Bend>4 ? 21.f : 33.f);
    float Desired=TargetSpeedKmh/3.6f;
    float T=FMath::Clamp((Desired-Speed)*.3f,0.f,.65f);
    float B=FMath::Clamp((Speed-Desired-.3f)*.4f,0.f,.7f);
    if(CrossTrackErrorM>5){T=0;B=.5f;TargetSpeedKmh=0;}
    SetControls(T,B,FMath::FInterpTo(Steering,Command,Delta,5));
}
