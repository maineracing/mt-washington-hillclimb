#pragma once

#include "CoreMinimal.h"

struct FWheelReplayFrame
{
    double Time=0;
    FTransform Body;
    TArray<FTransform> Bones;
    FVector Hub=FVector::ZeroVector;
    float LoadN=0, CompressionCm=0, SpeedKmh=0;
    float RoadAngle=0;
    bool Contact=false;
};

struct FSkidPassReading
{
    double SpeedKmh=0, OutsideCompressionCm=0, InsideLoadN=0, RollDeg=0;
    bool Valid=false;
};

struct FSetupStudy
{
    enum class EMode { Idle, Skidpad, Bumps };
    enum class EPhase { Running, NextPass, Results, Playback, Failed };
    EMode Mode=EMode::Idle;
    EPhase Phase=EPhase::Running;
    bool Active() const { return Mode!=EMode::Idle; }
    bool IsReplay() const { return Mode==EMode::Bumps; }
    float OriginalRate=0;
    int32 Pass=0;
    FString RunId, Status;
    FSkidPassReading Results[2];
    TArray<FWheelReplayFrame> Frames;
    TArray<float> BumpXcm, HeightMm;
    float MaxLoadN=1, TravelCm=1;
    double Position=0;
    int32 Frame=INDEX_NONE, Screenshots=0;
    bool Paused=false, Film=false;
};
