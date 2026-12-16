#pragma once
#include "CoreMinimal.h"

// Measurements are sampled from the native vehicle after physics. Times are
// simulation seconds. This protocol is deliberately separate from lap driving.
struct FCarBenchState {
    enum class EPhase { Idle, Settle, Bounce, Accelerate, Brake };
    EPhase Phase=EPhase::Idle;
    float Time=0,TotalTime=0,StableTime=0,LoadTime=0;
    double RestHeight=0;
    TArray<double> LoadIntegral={0,0,0,0};
    float BouncePeakCm=0,BounceMinCm=0,BounceRecoveryS=-1;
    float AccelerationS=0,BrakeEntryMps=0,BrakeTimeS=0,BrakeDistanceM=0,PreviousSpeed=0;
    bool bReachedSpeed=false,bStopped=false;
    FVector AccelerationStart=FVector::ZeroVector,BrakeStart=FVector::ZeroVector;
    TSharedPtr<class FJsonObject> Setup;
    TArray<float> ExpectedLoadsN;
    float FrontFrequencyHz=0,RearFrequencyHz=0;
    float SimulationStartS=0;
    int32 SetupRevision=0;
    FString RunId;
    bool bBumpLane=false;
    bool bSkidpad=false;
};

struct FSkidpadRunState {
    enum class EPhase { Settle, Drive, Brake, Pulse };
    FString Pulse;
    double PulseStartS=0;
    EPhase Phase=EPhase::Settle;
    TSharedPtr<class FJsonObject> Config;
    FString ConfigDigest,SamplePath,Samples;
    int32 Direction=1,Count=0;
    double PreviousAngle=0,Progress=0,Duration=0,MinDt=1e6,MaxDt=0;
    double SpeedIntegral=0,StableTime=0,RestRoll=0;
    double OutsideFrontCompressionIntegral=0,OutsideFrontValidTime=0;
    double PathRadiusCorrectionM=0,PathCorrectionMaxAbsM=0,PathCorrectionSaturatedS=0;
    FVector PreviousVelocity=FVector::ZeroVector;
    TSharedPtr<struct FCarSteeringMap> SteeringMap;
    double RearAxleXM=-1.315,WheelbaseM=2.675;
    FVector2D SteeringLayoutCm=FVector2D::ZeroVector;
    // speed, inward acceleration, inward yaw rate, inward steer, roll, slip,
    // radial error, heading error. Time-weighted first and second moments.
    TArray<double> Sum={0,0,0,0,0,0,0,0},Square={0,0,0,0,0,0,0,0};
    TArray<double> LoadIntegral={0,0,0,0},ContactLoss={0,0,0,0};
    double MaxSpeedError=0,MaxRadialError=0,MaxHeadingError=0;
    bool bStaticMeasured=false,bMeasuredLap=false,bStopped=false;
};

struct FBumpRunState {
    TSharedPtr<class FJsonObject> GeometryAudit;
    bool bSmooth=false;
    enum class EPhase { Settle, Drive, Brake };
    EPhase Phase=EPhase::Settle;
    TSharedPtr<class FJsonObject> Config;
    FString ConfigDigest,SamplePath,Samples;
    float SpeedIntegral=0,StableTime=0,PreviousVz=0,FilteredAcceleration=0;
    float RestPitch=0,RestRoll=0;
    float PeakRawAcceleration=0,PeakFilteredAcceleration=0,PeakHeaveCm=0,PeakPitchDeg=0;
    float MaxLaneErrorM=0,MaxSpeedErrorKmh=0,MinSampleDt=1e6f,MaxSampleDt=0;
    double WindowTime=0,AccelerationSquaredIntegral=0,SpeedErrorSquaredIntegral=0;
    int32 SampleCount=0;
    TArray<float> TravelMin={1e6f,1e6f,1e6f,1e6f},TravelMax={-1e6f,-1e6f,-1e6f,-1e6f};
    TArray<float> ContactLossS={0,0,0,0},PeakLoadN={0,0,0,0};
    TArray<bool> Crossed={false,false,false};
    TArray<float> CrossingSpeedsKmh={0,0,0};
    bool bStaticMeasured=false;
};
