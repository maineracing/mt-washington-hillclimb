#include "CarLab.h"
#include "CarTrace.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"

namespace {
constexpr int32 CarLabTraceMaxSamples=4096,CarLabTraceMaxBytes=4*1024*1024;
const TCHAR* TraceCsvHeader=TEXT("simulation_time_s,protocol_time_s,dt_s,x_m,speed_kmh,com_z_m,com_vz_m_s,vertical_a_raw_m_s2,vertical_a_filtered_m_s2,pitch_deg,roll_deg,FL_travel_cm,FR_travel_cm,RL_travel_cm,RR_travel_cm,FL_load_N,FR_load_N,RL_load_N,RR_load_N,FL_contact,FR_contact,RL_contact,RR_contact");
bool Number(const FString& Text,double& Value){
    // Validate the complete decimal grammar before Atod; no partial parsing.
    int32 I=0,Digits=0;const int32 N=Text.Len();
    if(I<N&&(Text[I]=='+'||Text[I]=='-'))++I;
    auto ReadDigits=[&](){int32 Count=0;while(I<N&&Text[I]>='0'&&Text[I]<='9'){++I;++Count;}return Count;};
    Digits+=ReadDigits();if(I<N&&Text[I]=='.'){++I;Digits+=ReadDigits();}
    if(!Digits)return false;
    if(I<N&&(Text[I]=='e'||Text[I]=='E')){++I;if(I<N&&(Text[I]=='+'||Text[I]=='-'))++I;if(!ReadDigits())return false;}
    if(I!=N)return false;Value=FCString::Atod(*Text);return FMath::IsFinite(Value);
}
bool Num(const TSharedPtr<FJsonObject>& O,const TCHAR* Key,double& V){return O.IsValid()&&O->TryGetNumberField(Key,V)&&FMath::IsFinite(V);}
TSharedPtr<FJsonObject> Obj(const TSharedPtr<FJsonObject>& O,const TCHAR* Key){const TSharedPtr<FJsonObject>* P=nullptr;return O.IsValid()&&O->TryGetObjectField(Key,P)?*P:nullptr;}
}

double FCarTraceSample::Value(int32 Metric,int32 Corner,bool Raw) const{
    if(Metric==0)return V[Raw?7:8];if(Metric==1)return HeaveCm;if(Metric==2)return PitchDeg;return V[11+FMath::Clamp(Corner,0,3)];
}
int32 FCarBumpTrace::Nearest(double X) const{
    if(Samples.IsEmpty())return INDEX_NONE;
    int32 Low=0,High=Samples.Num()-1;
    while(Low<High){const int32 Mid=(Low+High)/2;if(Samples[Mid].X()<X)Low=Mid+1;else High=Mid;}
    return Low>0&&FMath::Abs(Samples[Low-1].X()-X)<FMath::Abs(Samples[Low].X()-X)?Low-1:Low;
}

bool FCarBumpTrace::Load(const TSharedPtr<FJsonObject>& Result,FCarBumpTrace& Out,FString& Reason){
    Out=FCarBumpTrace();
    if(!ACarPawn::IsBenchResultValid(Result)||!ACarPawn::IsBumpProtocol(Result->GetStringField(TEXT("protocol")))){Reason=TEXT("Select a bump experiment to inspect its waveforms.");return false;}
    double Schema=0;if(Result->HasField(TEXT("sample_schema_version"))&&(!Result->TryGetNumberField(TEXT("sample_schema_version"),Schema)||(Schema!=1 && Schema!=2))){Reason=TEXT("This sample format is not supported by this viewer.");return false;}
    FString Declared;if(!Result->TryGetStringField(TEXT("samples_csv"),Declared)){Reason=TEXT("This result has no recorded sample file.");return false;}
    const FString Expected=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Experiments")/(Result->GetStringField(TEXT("run_id"))+TEXT(".samples.csv")));
    if(FPaths::GetCleanFilename(Declared)!=FPaths::GetCleanFilename(Expected)){Reason=TEXT("The sample path does not belong to this run.");return false;}
    const int64 Size=IFileManager::Get().FileSize(*Expected);
    if(Size<=0||Size>CarLabTraceMaxBytes){Reason=TEXT("The sample file is missing or exceeds the 4 MB limit.");return false;}
    TArray<uint8> Bytes;if(!FFileHelper::LoadFileToArray(Bytes,*Expected)||Bytes.Num()>CarLabTraceMaxBytes){Reason=TEXT("The sample file could not be read.");return false;}
    FString Digest;const bool HasDigest=Result->HasField(TEXT("samples_digest_md5"));
    if(Schema==2 && !HasDigest){Reason=TEXT("Missing sample checksum.");return false;}
    if(HasDigest&&(!Result->TryGetStringField(TEXT("samples_digest_md5"),Digest)||!FMD5::HashBytes(Bytes.GetData(),Bytes.Num()).Equals(Digest,ESearchCase::IgnoreCase))){Reason=TEXT("The sample file differs from its saved checksum.");return false;}
    FString Text;FFileHelper::BufferToString(Text,Bytes.GetData(),Bytes.Num());
    if(!Parse(Text,Result,Out,Reason))return false;
    Out.SourcePath=Expected;Out.bChecksumVerified=HasDigest;return true;
}

bool FCarBumpTrace::Parse(const FString& Text,const TSharedPtr<FJsonObject>& Result,FCarBumpTrace& Out,FString& Reason){
    Out=FCarBumpTrace();
    auto Fail=[&](const FString& Message){Out=FCarBumpTrace();Reason=Message;return false;};
    if(Text.Len()>CarLabTraceMaxBytes||!ACarPawn::IsBenchResultValid(Result)||!ACarPawn::IsBumpProtocol(Result->GetStringField(TEXT("protocol"))))return Fail(TEXT("Unsupported or invalid bump result."));
    const auto M=Obj(Result,TEXT("metrics")),C=Obj(Obj(Result,TEXT("conditions")),TEXT("course"));
    double Count=0,RestZ=0,RestPitch=0,StartTime=0,EndTime=0,Target=0,MaxDt=0;
    if(!Num(M,TEXT("sample_count"),Count)||Count<0||Count>CarLabTraceMaxSamples||Count!=FMath::FloorToDouble(Count))return Fail(TEXT("The recorded sample count is invalid."));
    if(!Count)return Fail(TEXT("No samples were measured before this experiment ended."));
    if(!Num(M,TEXT("static_rest_com_z_m"),RestZ)||!Num(M,TEXT("static_rest_pitch_deg"),RestPitch)||!Num(Result,TEXT("simulation_start_s"),StartTime)||!Num(Result,TEXT("simulation_end_s"),EndTime)||EndTime<=StartTime||!Num(C,TEXT("measurement_start_x_m"),Out.StartX)||!Num(C,TEXT("measurement_end_x_m"),Out.EndX)||Out.EndX<=Out.StartX||!Num(C,TEXT("vertical_acceleration_filter_hz"),Out.FilterHz)||Out.FilterHz<=0||!Num(C,TEXT("target_speed_kmh"),Target)||!Num(C,TEXT("max_sample_interval_s"),MaxDt)||MaxDt<=0)return Fail(TEXT("Measurement window or reference metadata is missing."));
    TArray<FString> Lines;Text.ParseIntoArrayLines(Lines,false);
    while(!Lines.IsEmpty()&&Lines.Last().TrimStartAndEnd().IsEmpty())Lines.Pop();
    double Schema=1;
    Result->TryGetNumberField(TEXT("sample_schema_version"),Schema);
    const bool HasTireLoads=Schema==2;
    const FString ExpectedHeader=HasTireLoads
        ? FString(TraceCsvHeader).Replace(TEXT("_load_N"),TEXT("_spring_force_N"))+TEXT(",FL_tire_load_N,FR_tire_load_N,RL_tire_load_N,RR_tire_load_N")
        : FString(TraceCsvHeader);
    if(Lines.Num()!=int32(Count)+1||Lines[0].TrimStartAndEnd()!=ExpectedHeader)return Fail(TEXT("Sample count or column names differ from the recorded format."));
    double Duration=0,Square=0,Peak=0,RawPeak=0,Heave=0,Pitch=0,SpeedPeak=0,SpeedSquare=0,MinDt=1.e9,MeasuredMaxDt=0;
    double TravelMin[4]={1.e9,1.e9,1.e9,1.e9},TravelMax[4]={-1.e9,-1.e9,-1.e9,-1.e9},ContactLoss[4]={},LoadPeak[4]={};
    for(int32 I=1;I<Lines.Num();++I){
        TArray<FString> Cells;Lines[I].ParseIntoArray(Cells,TEXT(","),false);
        if(Cells.Num()!=(23+(HasTireLoads?4:0)))return Fail(TEXT("A sample row has missing or extra values."));
        FCarTraceSample S;for(int32 J=0;J<23;++J)if(!Number(Cells[J].TrimStartAndEnd(),S.V[J]))return Fail(TEXT("A sample contains an invalid or nonfinite number."));
        double TireLoads[4]={};
        if(HasTireLoads){
            for(int32 Wheel=0; Wheel<4; ++Wheel){
                const double Expected=S.V[19+Wheel]==1 ? FMath::Max(0.,S.V[15+Wheel]) : 0.;
                if(!Number(Cells[23+Wheel],TireLoads[Wheel]) || !FMath::IsNearlyEqual(TireLoads[Wheel],Expected,.0001))
                    return Fail(TEXT("Tire load differs from the spring force and contact flag."));
            }
        }
        const double Dt=S.V[2];
        if(Dt<=0||Dt>MaxDt+1.e-6||S.X()<Out.StartX-.0001||S.X()>Out.EndX+.0001||S.V[0]<StartTime-.05||S.V[0]>EndTime+.05||S.V[1]<=0)return Fail(TEXT("A sample falls outside its time or distance window."));
        for(int32 J=0;J<4;++J)if(S.V[19+J]!=0&&S.V[19+J]!=1)return Fail(TEXT("Wheel contact values must be zero or one."));
        if(!Out.Samples.IsEmpty()){
            const auto& P=Out.Samples.Last();
            // World timestamps are floats and lose precision in long sessions;
            // protocol time and explicit dt retain the derivative's cadence.
            const auto& First=Out.Samples[0];
            if(S.X()<P.X()||FMath::Abs(S.V[1]-P.V[1]-Dt)>.0001||S.V[0]<P.V[0]||FMath::Abs((S.V[0]-S.V[1])-(First.V[0]-First.V[1]))>.02)return Fail(TEXT("Sample times or forward progress are inconsistent."));
            if(FMath::Abs((S.V[6]-P.V[6])/Dt-S.V[7])>.002)return Fail(TEXT("Velocity and raw acceleration do not agree."));
            const double Alpha=1-FMath::Exp(-2*PI*Out.FilterHz*Dt);
            if(FMath::Abs(P.V[8]+Alpha*(S.V[7]-P.V[8])-S.V[8])>.0002)return Fail(TEXT("The acceleration filter does not match the recorded definition."));
        }
        S.HeaveCm=(S.V[5]-RestZ)*100;S.PitchDeg=FMath::FindDeltaAngleDegrees(RestPitch,S.V[9]);
        Duration+=Dt;Square+=S.V[8]*S.V[8]*Dt;Peak=FMath::Max(Peak,FMath::Abs(S.V[8]));RawPeak=FMath::Max(RawPeak,FMath::Abs(S.V[7]));
        Heave=FMath::Max(Heave,FMath::Abs(S.HeaveCm));Pitch=FMath::Max(Pitch,FMath::Abs(S.PitchDeg));
        const double Error=S.V[4]-Target;SpeedPeak=FMath::Max(SpeedPeak,FMath::Abs(Error));SpeedSquare+=Error*Error*Dt;MinDt=FMath::Min(MinDt,Dt);MeasuredMaxDt=FMath::Max(MeasuredMaxDt,Dt);
        for(int32 J=0;J<4;++J){TravelMin[J]=FMath::Min(TravelMin[J],S.V[11+J]);TravelMax[J]=FMath::Max(TravelMax[J],S.V[11+J]);if(!S.Contact(J))ContactLoss[J]+=Dt;LoadPeak[J]=FMath::Max(LoadPeak[J],S.V[15+J]);}
        Out.Samples.Add(S);
    }
    if(Result->GetBoolField(TEXT("completed"))&&(Out.Samples[0].X()>Out.StartX+.5||Out.Samples.Last().X()<Out.EndX-.5))return Fail(TEXT("The completed run does not cover its measurement window."));
    auto Close=[&](const TCHAR* Key,double Actual,double Tolerance){double V=0;return Num(M,Key,V)&&FMath::Abs(V-Actual)<=Tolerance;};
    if(!Close(TEXT("measurement_duration_s"),Duration,.00001)||!Close(TEXT("sample_interval_min_s"),MinDt,1.e-6)||!Close(TEXT("sample_interval_max_s"),MeasuredMaxDt,1.e-6)||!Close(TEXT("vertical_acceleration_filtered_peak_m_s2"),Peak,.0001)||!Close(TEXT("vertical_acceleration_raw_peak_m_s2"),RawPeak,.0001)||!Close(TEXT("vertical_acceleration_filtered_rms_m_s2"),FMath::Sqrt(Square/Duration),.0001)||!Close(TEXT("body_heave_peak_cm"),Heave,.001)||!Close(TEXT("pitch_excursion_peak_deg"),Pitch,.001)||!Close(TEXT("speed_error_max_kmh"),SpeedPeak,.0001)||!Close(TEXT("speed_error_rms_kmh"),FMath::Sqrt(SpeedSquare/Duration),.0001))return Fail(TEXT("Sample measurements differ from the saved result summary."));
    for(int32 K=0;K<3;++K){
        const TCHAR* Key=K==0?TEXT("corner_travel_range_cm"):K==1?TEXT("corner_contact_loss_s"):TEXT("corner_suspension_force_peak_n");
        const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;if(!M->TryGetArrayField(Key,Values)||Values->Num()!=4)return Fail(TEXT("Corner summary data is missing."));
        for(int32 J=0;J<4;++J){const double Actual=K==0?TravelMax[J]-TravelMin[J]:K==1?ContactLoss[J]:LoadPeak[J];if((*Values)[J]->Type!=EJson::Number||FMath::Abs((*Values)[J]->AsNumber()-Actual)>(K==2?.01:.001))return Fail(TEXT("Wheel samples differ from the saved corner summary."));}
    }
    const TArray<TSharedPtr<FJsonValue>>* Bumps=nullptr;
    if(!C->TryGetArrayField(TEXT("bumps"),Bumps)||Bumps->Num()!=3)return Fail(TEXT("Bump references are missing."));
    for(const auto& V:*Bumps){
        if(V->Type!=EJson::Object)return Fail(TEXT("A bump reference is invalid."));
        double X=0,Length=0,Height=0;if(!Num(V->AsObject(),TEXT("center_x_m"),X)||!Num(V->AsObject(),TEXT("length_m"),Length)||!Num(V->AsObject(),TEXT("height_m"),Height)||Length<=0||Height<=0)return Fail(TEXT("A bump reference is invalid."));
        // Same nominal front-axle location used by bump_lane_v1 crossings.
        Out.EntryX.Add(X-Length/2-1.36);Out.EntryLabels.Add(FString::Printf(TEXT("%.0f mm"),Height*1000));
    }
    Out.RunId=Result->GetStringField(TEXT("run_id"));Reason=TEXT("Recorded samples agree with the result summary.");return true;
}

void ACarPawn::ToggleBenchTrace(){
    if(bBenchRunning||(!bSetupOpen&&!bHistoryOpen))return;
    if(!bHistoryOpen)ToggleBenchHistory();
    bTraceOpen=!bTraceOpen;if(bTraceOpen){RefreshBenchTrace();TracePeak();}
}
void ACarPawn::RefreshBenchTrace(){
    ++TraceRevision;
    TraceA=FCarBumpTrace();TraceB=FCarBumpTrace();SkidTraceA=FCarSkidpadTrace();SkidTraceB=FCarSkidpadTrace();bTraceOverlay=false;
    const auto Selected=SelectedBenchResult();bSkidTrace=Selected.IsValid()&&Selected->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1");
    if(bSkidTrace){
        if(!FCarSkidpadTrace::Load(Selected,SkidTraceB,TraceMessage)){TraceReferenceMessage=TEXT("No overlay until selected samples pass checks.");return;}
        TraceCursorX=FMath::Clamp(TraceCursorX,0.,100.);
        if(!AreBenchResultsComparable(BenchReference,Selected,TraceReferenceMessage)||!FCarSkidpadTrace::Load(BenchReference,SkidTraceA,TraceReferenceMessage))return;
        bTraceOverlay=true;TraceReferenceMessage=TEXT("Matching conditions; both sample files checked. Gold A / mint B.");return;
    }
    if(!FCarBumpTrace::Load(SelectedBenchResult(),TraceB,TraceMessage)){TraceReferenceMessage=TEXT("No overlay until selected samples are available.");return;}
    TraceCursorX=FMath::Clamp(TraceCursorX,TraceB.StartX,TraceB.EndX);
    if(!AreBenchResultsComparable(BenchReference,SelectedBenchResult(),TraceReferenceMessage))return;
    if(!FCarBumpTrace::Load(BenchReference,TraceA,TraceReferenceMessage))return;
    bTraceOverlay=true;TraceReferenceMessage=TEXT("A/B conditions match; both sample files checked.");
}
void ACarPawn::MoveTraceCursor(int32 Direction,bool Fine){
    if(bTraceOpen&&bSkidTrace){if(!SkidTraceB.Samples.IsEmpty())TraceCursorX=FMath::Clamp(TraceCursorX+Direction*(Fine?.1:1.),0.,100.);return;}
    if(!bTraceOpen||TraceB.Samples.IsEmpty())return;
    TraceCursorX=FMath::Clamp(TraceCursorX+Direction*(Fine?.025:.25),TraceB.StartX,TraceB.EndX);
}
void ACarPawn::TracePeak(){
    if(bTraceOpen&&bSkidTrace){
        if(SkidTraceB.Samples.IsEmpty())return;
        int32 Peak=0;for(int32 I=1;I<SkidTraceB.Samples.Num();++I)if(FMath::Abs(SkidTraceB.Samples[I].V[18])>FMath::Abs(SkidTraceB.Samples[Peak].V[18]))Peak=I;
        TraceCursorX=FMath::Clamp(SkidTraceB.Samples[Peak].LapPercent,0.,100.);return;
    }
    if(!bTraceOpen||TraceB.Samples.IsEmpty())return;
    const int32 Column=bTraceRaw?7:8;int32 Peak=0;
    for(int32 I=1;I<TraceB.Samples.Num();++I)if(FMath::Abs(TraceB.Samples[I].V[Column])>FMath::Abs(TraceB.Samples[Peak].V[Column]))Peak=I;
    TraceCursorX=TraceB.Samples[Peak].X();
}
