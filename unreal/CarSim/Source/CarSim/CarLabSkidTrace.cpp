#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include <limits>

namespace {
constexpr double SkidTraceTau=6.2831853071795864769;
constexpr int32 CarLabSkidTraceMaxSamples=8192,CarLabSkidTraceMaxBytes=8*1024*1024;
const TCHAR* SkidTraceCsvHeader=TEXT("simulation_time_s,protocol_time_s,dt_s,progress_rad,root_x_m,root_y_m,com_x_m,com_y_m,speed_kmh,com_vx_m_s,com_vy_m_s,yaw_deg,yaw_rate_rad_s,radial_error_m,heading_error_deg,steering_input,FL_steer_deg,FR_steer_deg,lateral_accel_right_m_s2,roll_deg,roll_excursion_deg,body_sideslip_deg,FL_load_N,FR_load_N,RL_load_N,RR_load_N,FL_contact,FR_contact,RL_contact,RR_contact");
bool Decimal(const FString& Text,double& Value){
    int32 I=0,Digits=0;const int32 N=Text.Len();
    if(I<N&&(Text[I]=='+'||Text[I]=='-'))++I;
    auto Read=[&](){int32 Count=0;while(I<N&&Text[I]>='0'&&Text[I]<='9'){++I;++Count;}return Count;};
    Digits+=Read();if(I<N&&Text[I]=='.'){++I;Digits+=Read();}if(!Digits)return false;
    if(I<N&&(Text[I]=='e'||Text[I]=='E')){++I;if(I<N&&(Text[I]=='+'||Text[I]=='-'))++I;if(!Read())return false;}
    if(I!=N)return false;Value=FCString::Atod(*Text);return FMath::IsFinite(Value);
}
TSharedPtr<FJsonObject> Object(const TSharedPtr<FJsonObject>& O,const TCHAR* Key){const TSharedPtr<FJsonObject>* V=nullptr;return O.IsValid()&&O->TryGetObjectField(Key,V)?*V:nullptr;}
double Number(const TSharedPtr<FJsonObject>& O,const TCHAR* Key){double V=0;return O.IsValid()&&O->TryGetNumberField(Key,V)&&FMath::IsFinite(V)?V:std::numeric_limits<double>::quiet_NaN();}
bool Close(double A,double B,double Tolerance){return FMath::IsFinite(A)&&FMath::IsFinite(B)&&FMath::Abs(A-B)<=Tolerance;}
double Wrap(double Degrees){return FMath::Fmod(FMath::Fmod(Degrees+180.,360.)+360.,360.)-180.;}
}

int32 FCarSkidpadTrace::Nearest(double Percent) const {
    if(Samples.IsEmpty())return INDEX_NONE;
    int32 Low=0,High=Samples.Num()-1;
    while(Low<High){const int32 Mid=(Low+High)/2;if(Samples[Mid].LapPercent<Percent)Low=Mid+1;else High=Mid;}
    return Low>0&&FMath::Abs(Samples[Low-1].LapPercent-Percent)<FMath::Abs(Samples[Low].LapPercent-Percent)?Low-1:Low;
}
bool FCarSkidpadTrace::Load(const TSharedPtr<FJsonObject>& Result,FCarSkidpadTrace& Out,FString& Reason){
    Out=FCarSkidpadTrace();
    if(!ACarPawn::IsBenchResultValid(Result)||Result->GetStringField(TEXT("protocol"))!=TEXT("skidpad_v1")||!Result->GetBoolField(TEXT("completed"))){Reason=TEXT("Select a completed skidpad experiment with recorded samples.");return false;}
    const double Schema=Number(Result,TEXT("sample_schema_version"));
    if(Schema!=1 && Schema!=2){Reason=TEXT("Unsupported skidpad sample schema.");return false;}
    FString Declared,Digest;
    const FString Expected=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Experiments")/(Result->GetStringField(TEXT("run_id"))+TEXT(".skidpad.csv")));
    if(!Result->TryGetStringField(TEXT("samples_csv"),Declared)||FPaths::GetCleanFilename(Declared)!=FPaths::GetCleanFilename(Expected)){Reason=TEXT("The sample path does not belong to this run.");return false;}
    const int64 Size=IFileManager::Get().FileSize(*Expected);
    if(Size<=0||Size>CarLabSkidTraceMaxBytes){Reason=TEXT("The sample file is missing or exceeds 8 MB.");return false;}
    TArray<uint8> Bytes;
    if(!FFileHelper::LoadFileToArray(Bytes,*Expected)||Bytes.Num()>CarLabSkidTraceMaxBytes||!Result->TryGetStringField(TEXT("samples_digest_md5"),Digest)||!FMD5::HashBytes(Bytes.GetData(),Bytes.Num()).Equals(Digest,ESearchCase::IgnoreCase)){Reason=TEXT("The sample checksum is missing or differs from the saved file.");return false;}
    FString Text;FFileHelper::BufferToString(Text,Bytes.GetData(),Bytes.Num());
    if(!Parse(Text,Result,Out,Reason))return false;
    Out.SourcePath=Expected;Out.bChecksumVerified=true;return true;
}
bool FCarSkidpadTrace::Parse(const FString& Text,const TSharedPtr<FJsonObject>& Result,FCarSkidpadTrace& Out,FString& Reason){
    Out=FCarSkidpadTrace();
    auto Fail=[&](const TCHAR* Message){Out=FCarSkidpadTrace();Reason=Message;return false;};
    if(Text.Len()>CarLabSkidTraceMaxBytes||!ACarPawn::IsBenchResultValid(Result)||Result->GetStringField(TEXT("protocol"))!=TEXT("skidpad_v1")||!Result->GetBoolField(TEXT("completed")))return Fail(TEXT("A completed skidpad result is required."));
    const auto M=Object(Result,TEXT("metrics")),Conditions=Object(Result,TEXT("conditions")),Course=Object(Conditions,TEXT("course"));
    const double Count=Number(M,TEXT("sample_count")),Sign=Number(Conditions,TEXT("turn_sign"));
    const double Warm=Number(Course,TEXT("warmup_laps")),Laps=Number(Course,TEXT("measurement_laps")),Radius=Number(Course,TEXT("radius_m"));
    const double CX=Number(Course,TEXT("center_x_m")),CY=Number(Course,TEXT("center_y_m")),RestRoll=Number(M,TEXT("static_rest_roll_deg"));
    const double Start=Number(Result,TEXT("simulation_start_s")),End=Number(Result,TEXT("simulation_end_s")),Target=Number(Course,TEXT("target_speed_kmh")),MaxDt=Number(Course,TEXT("max_sample_interval_s"));
    if(!FMath::IsFinite(Count)||Count<=1000||Count>CarLabSkidTraceMaxSamples||Count!=FMath::FloorToDouble(Count)||(Sign!=1&&Sign!=-1)||!FMath::IsFinite(Warm)||Warm<0||!FMath::IsFinite(Laps)||Laps<=0||!FMath::IsFinite(Radius)||Radius<=0||!FMath::IsFinite(CX)||!FMath::IsFinite(CY)||!FMath::IsFinite(RestRoll)||!FMath::IsFinite(Start)||!FMath::IsFinite(End)||End<=Start||!FMath::IsFinite(Target)||Target<=0||!FMath::IsFinite(MaxDt)||MaxDt<=0)return Fail(TEXT("Invalid sample count, circle or reference metadata."));
    TArray<FString> Lines;Text.ParseIntoArrayLines(Lines,false);
    while(!Lines.IsEmpty()&&Lines.Last().TrimStartAndEnd().IsEmpty())Lines.Pop();
    double Schema=1;
    Result->TryGetNumberField(TEXT("sample_schema_version"),Schema);
    const bool HasTireLoads=Schema==2;
    const FString ExpectedHeader=HasTireLoads
        ? FString(SkidTraceCsvHeader).Replace(TEXT("_load_N"),TEXT("_spring_force_N"))+TEXT(",FL_tire_load_N,FR_tire_load_N,RL_tire_load_N,RR_tire_load_N")
        : FString(SkidTraceCsvHeader);
    if(Lines.Num()!=int32(Count)+1||Lines[0].TrimStartAndEnd()!=ExpectedHeader)return Fail(TEXT("Sample count or column names differ from the recorded format."));
    Out.Direction=int32(Sign);Out.RunId=Result->GetStringField(TEXT("run_id"));
    double Total=0,Sum[8]={},Square[8]={},Loads[4]={},Loss[4]={},MaxError[3]={},Offset=0;
    for(int32 Row=1;Row<Lines.Num();++Row){
        TArray<FString> Cells;Lines[Row].ParseIntoArray(Cells,TEXT(","),false);
        if(Cells.Num()!=(30+(HasTireLoads?4:0)))return Fail(TEXT("A sample has the wrong column count."));
        FCarSkidpadSample S;for(int32 I=0;I<30;++I)if(!Decimal(Cells[I].TrimStartAndEnd(),S.V[I]))return Fail(TEXT("A sample contains an invalid or nonfinite number."));
        double TireLoads[4]={};
        if(HasTireLoads){
            for(int32 Wheel=0; Wheel<4; ++Wheel){
                const double Expected=S.V[26+Wheel]==1 ? FMath::Max(0.,S.V[22+Wheel]) : 0.;
                if(!Decimal(Cells[30+Wheel],TireLoads[Wheel]) || !FMath::IsNearlyEqual(TireLoads[Wheel],Expected,.0001))
                    return Fail(TEXT("Tire load differs from the spring force and contact flag."));
            }
        }
        const double* V=S.V;const double Dt=V[2],Yaw=FMath::DegreesToRadians(V[11]);
        if(!Close(Dt,1./120,1.e-7)||Dt>MaxDt+1.e-7||V[0]<Start-.05||V[0]>End+.05)return Fail(TEXT("A sample is outside the controlled 120 Hz time window."));
        if(Row==1)Offset=V[0]-V[1];
        if(!Close(V[0]-V[1],Offset,.02)||V[1]<0||FMath::Abs(V[15])>1.000001)return Fail(TEXT("Invalid sample timestamp or steering input."));
        const double X=V[4]-CX,Y=V[5]-CY,Angle=FMath::Atan2(Y,X);
        const double Slip=FMath::RadiansToDegrees(FMath::Atan2(-FMath::Sin(Yaw)*V[9]+FMath::Cos(Yaw)*V[10],FMath::Cos(Yaw)*V[9]+FMath::Sin(Yaw)*V[10]));
        if(!Close(FMath::Sqrt(X*X+Y*Y)-Radius,V[13],2.e-6)||!Close(Wrap(FMath::RadiansToDegrees(Angle)+Sign*90-V[11]),V[14],5.e-5)||!Close(FMath::Sqrt(V[9]*V[9]+V[10]*V[10])*3.6,V[8],5.e-6)||!Close(Slip,V[21],2.e-5)||!Close(Wrap(V[19]-RestRoll),V[20],2.e-5))return Fail(TEXT("Circle geometry, speed, sideslip or roll differs from samples."));
        if(Row>1){
            const double* P=Out.Samples.Last().V;
            const double Accel=(-(V[9]-P[9])*FMath::Sin(Yaw)+(V[10]-P[10])*FMath::Cos(Yaw))/Dt;
            const double PreviousAngle=FMath::Atan2(P[5]-CY,P[4]-CX);
            if(V[3]<=P[3]||!Close(V[0]-P[0],Dt,1.e-4)||!Close(V[1]-P[1],Dt,1.e-4)||!Close(Sign*FMath::DegreesToRadians(Wrap(FMath::RadiansToDegrees(Angle-PreviousAngle))),V[3]-P[3],2.e-6)||!Close(Accel,V[18],.0003))return Fail(TEXT("Sample cadence, angular progress or velocity-derived acceleration is inconsistent."));
        }
        const double Values[]={V[8],Sign*V[18],Sign*FMath::RadiansToDegrees(V[12]),Sign*(V[16]+V[17])*.5,V[20],Sign*V[21],V[13],V[14]};
        Total+=Dt;for(int32 I=0;I<8;++I){Sum[I]+=Values[I]*Dt;Square[I]+=Values[I]*Values[I]*Dt;}
        MaxError[0]=FMath::Max(MaxError[0],FMath::Abs(V[8]-Target));MaxError[1]=FMath::Max(MaxError[1],FMath::Abs(V[13]));MaxError[2]=FMath::Max(MaxError[2],FMath::Abs(V[14]));
        for(int32 I=0;I<4;++I){if(V[26+I]!=0&&V[26+I]!=1)return Fail(TEXT("Invalid corner contact flag."));Loads[I]+=(HasTireLoads?TireLoads[I]:V[22+I])*Dt;if(V[26+I]==0)Loss[I]+=Dt;}
        S.LapPercent=100*(V[3]-SkidTraceTau*Warm)/(SkidTraceTau*Laps);Out.Samples.Add(S);
    }
    if(!Close(Out.Samples[0].V[3],SkidTraceTau*Warm,.01)||!Close(Out.Samples.Last().V[3],SkidTraceTau*(Warm+Laps),.01)||!Close(Total,Number(M,TEXT("measurement_duration_s")),1.e-5)||!Close(Number(M,TEXT("sample_interval_min_s")),1./120,1.e-7)||!Close(Number(M,TEXT("sample_interval_max_s")),1./120,1.e-7))return Fail(TEXT("Angular coverage or duration differs from the result."));
    const TCHAR* Means[]={TEXT("speed_mean_kmh"),TEXT("lateral_acceleration_inward_mean_m_s2"),TEXT("yaw_rate_inward_mean_deg_s"),TEXT("front_roadwheel_angle_inward_mean_deg"),TEXT("roll_excursion_mean_deg"),TEXT("body_sideslip_inward_mean_deg"),TEXT("radial_error_mean_m"),TEXT("heading_error_mean_deg")};
    const TCHAR* Stds[]={TEXT("speed_std_kmh"),TEXT("lateral_acceleration_std_m_s2"),TEXT("yaw_rate_std_deg_s"),TEXT("front_roadwheel_angle_std_deg"),TEXT("roll_std_deg"),TEXT("body_sideslip_std_deg"),TEXT("radial_error_std_m"),TEXT("heading_error_std_deg")};
    for(int32 I=0;I<8;++I){const double Mean=Sum[I]/Total,Std=FMath::Sqrt(FMath::Max(0.,Square[I]/Total-Mean*Mean));if(!Close(Mean,Number(M,Means[I]),2.e-5)||!Close(Std,Number(M,Stds[I]),2.e-5))return Fail(TEXT("A time-weighted mean or standard deviation differs from the samples."));}
    if(!Close(FMath::Sqrt(Square[6]/Total),Number(M,TEXT("radial_error_rms_m")),2.e-6)||!Close(MaxError[0],Number(M,TEXT("speed_error_max_kmh")),2.e-6)||!Close(MaxError[1],Number(M,TEXT("radial_error_max_m")),2.e-6)||!Close(MaxError[2],Number(M,TEXT("heading_error_max_deg")),2.e-6))return Fail(TEXT("A measured RMS or peak driver error differs from the samples."));
    const TArray<TSharedPtr<FJsonValue>> *RecordedLoads=nullptr,*RecordedLoss=nullptr;
    if(!M->TryGetArrayField(TEXT("corner_load_mean_n"),RecordedLoads)||!M->TryGetArrayField(TEXT("corner_contact_loss_s"),RecordedLoss)||RecordedLoads->Num()!=4||RecordedLoss->Num()!=4)return Fail(TEXT("Corner summaries are missing."));
    for(int32 I=0;I<4;++I)if((*RecordedLoads)[I]->Type!=EJson::Number||(*RecordedLoss)[I]->Type!=EJson::Number||!Close(Loads[I]/Total,(*RecordedLoads)[I]->AsNumber(),.001)||!Close(Loss[I],(*RecordedLoss)[I]->AsNumber(),1.e-5))return Fail(TEXT("A corner load or contact duration differs from samples."));
    const TCHAR* SteadyKeys[]={TEXT("speed_std_kmh"),TEXT("lateral_acceleration_std_m_s2"),TEXT("yaw_rate_std_deg_s"),TEXT("roll_std_deg")};
    const TCHAR* SteadyLimits[]={TEXT("speed_std_limit_kmh"),TEXT("lateral_accel_std_limit_m_s2"),TEXT("yaw_rate_std_limit_deg_s"),TEXT("roll_std_limit_deg")};
    for(int32 I=0;I<4;++I){const double Limit=Number(Course,SteadyLimits[I]);if(!FMath::IsFinite(Limit)||Limit<=0||Number(M,SteadyKeys[I])>Limit)return Fail(TEXT("A reconstructed steady-state measurement exceeds its recorded limit."));}
    if(!ACarPawn::AreBenchResultsComparable(Result,Result,Reason)){Out=FCarSkidpadTrace();return false;}
    Reason=TEXT("Completed skidpad / geometry, cadence and numeric summaries checked.");return true;
}
