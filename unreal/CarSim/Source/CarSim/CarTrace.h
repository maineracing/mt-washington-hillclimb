#pragma once
#include "CoreMinimal.h"

// The native bump_lane_v1 CSV contract. Values retain their recorded units.
struct FCarTraceSample {
    double V[23]={};
    double HeaveCm=0,PitchDeg=0;
    double X() const{return V[3];}
    double Value(int32 Metric,int32 Corner,bool Raw) const;
    bool Contact(int32 Corner) const{return V[19+Corner]>.5;}
};

struct FCarBumpTrace {
    TArray<FCarTraceSample> Samples;
    FString RunId,SourcePath;
    bool bChecksumVerified=false;
    double StartX=0,EndX=0,FilterHz=0;
    TArray<double> EntryX;
    TArray<FString> EntryLabels;
    int32 Nearest(double X) const;
    static bool Load(const TSharedPtr<class FJsonObject>& Result,FCarBumpTrace& Out,FString& Reason);
    static bool Parse(const FString& Text,const TSharedPtr<class FJsonObject>& Result,FCarBumpTrace& Out,FString& Reason);
};

// Native skidpad_v1 samples. The plot axis is measured angular lap percent,
// so two runs align by position around the circle rather than elapsed time.
struct FCarSkidpadSample {
    double V[30]={};
    double LapPercent=0;
    double Value(int32 Metric,int32 Direction) const {
        if(Metric==0)return Direction*V[18];
        if(Metric==1)return V[20];
        if(Metric==2)return Direction*(V[16]+V[17])*.5;
        return V[13];
    }
};
struct FCarSkidpadTrace {
    TArray<FCarSkidpadSample> Samples;
    FString RunId,SourcePath;
    int32 Direction=1;
    bool bChecksumVerified=false;
    int32 Nearest(double Percent) const;
    static bool Load(const TSharedPtr<class FJsonObject>& Result,FCarSkidpadTrace& Out,FString& Reason);
    static bool Parse(const FString& Text,const TSharedPtr<class FJsonObject>& Result,FCarSkidpadTrace& Out,FString& Reason);
};
