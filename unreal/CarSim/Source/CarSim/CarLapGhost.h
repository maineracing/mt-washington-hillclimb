#pragma once

#include "CoreMinimal.h"

struct FGhostPoint
{
    float Distance=0, Time=0; // Spline centimetres and simulation seconds.
    FVector3f Position=FVector3f::ZeroVector;
    FQuat4f Rotation=FQuat4f::Identity;

    static FGhostPoint Blend(const FGhostPoint& A,const FGhostPoint& B,float Alpha);
};

struct FGhostLap
{
    TArray<FGhostPoint> Points;
    bool IsSet() const {return Points.Num()>1;}
    float Duration() const {return IsSet()?Points.Last().Time:0;}
    float TimeAtDistance(float Distance) const;
    FGhostPoint AtTime(float Time) const;
    bool LoadBest(const FString& Directory,uint32 Course,uint8 Driver,float Length);
    bool SaveBest(const FString& Directory,uint32 Course,uint8 Driver,float Length);
};

struct FCarLapGhost
{
    FGhostLap Best, Current;
    FGhostPoint Previous;
    double Clock=0;
    float Furthest=0, Delta=0, Change50=0;
    uint32 Course=0;
    FString Directory;
    bool Enabled=false, HasPrevious=false, Armed=false, GridStart=false, PreviousOnRoad=false;
    bool HasDelta=false, HasChange=false, Visible=false, SaveFailed=false;
    FString InvalidReason;
};
