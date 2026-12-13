#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

void ACarLabGameMode::FinishTraceTest(ACarPawn* C){
    auto Report=MakeShared<FJsonObject>(),Checks=MakeShared<FJsonObject>();bool Passed=true;int32 Rejected=0;
    auto Check=[&](const TCHAR* Name,bool Value){Checks->SetBoolField(Name,Value);Passed&=Value;};
    const auto Result=C->LastBenchResult;
    FCarBumpTrace Data;FString Reason,Text;
    const bool Loaded=Result.IsValid()&&Result->GetBoolField(TEXT("completed"))&&FCarBumpTrace::Load(Result,Data,Reason);
    Check(TEXT("actual_native_samples_loaded"),Loaded);
    if(Loaded){
        Check(TEXT("actual_saved_checksum_verified"),Data.bChecksumVerified);
        Report->SetStringField(TEXT("source_result_json"),C->BenchReportPath);Report->SetStringField(TEXT("source_samples_csv"),Data.SourcePath);
        FFileHelper::LoadFileToString(Text,*Data.SourcePath);
        FString Json;auto Writer=TJsonWriterFactory<>::Create(&Json);FJsonSerializer::Serialize(Result.ToSharedRef(),Writer);
        auto Clone=[&](){TSharedPtr<FJsonObject> O;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),O);return O;};
        TArray<FString> Lines;Text.ParseIntoArrayLines(Lines,true);
        auto ChangedCell=[&](int32 Row,int32 Column,const FString& Value){auto Changed=Lines;TArray<FString> Cells;Changed[Row].ParseIntoArray(Cells,TEXT(","),false);Cells[Column]=Value;Changed[Row]=FString::Join(Cells,TEXT(","));return FString::Join(Changed,TEXT("\n"))+TEXT("\n");};
        auto RejectText=[&](const TCHAR* Name,const FString& Changed,const TSharedPtr<FJsonObject>& Metadata){FCarBumpTrace Invalid;FString Error;const bool RejectedCase=!FCarBumpTrace::Parse(Changed,Metadata,Invalid,Error)&&Invalid.Samples.IsEmpty();Check(Name,RejectedCase);if(RejectedCase)++Rejected;};
        RejectText(TEXT("wrong_columns_rejected"),Text.Replace(TEXT("com_vz_m_s"),TEXT("unknown_velocity")),Result);
        RejectText(TEXT("nonfinite_rejected"),ChangedCell(4,6,TEXT("nan")),Result);
        RejectText(TEXT("partial_number_rejected"),ChangedCell(4,6,TEXT("1oops")),Result);
        RejectText(TEXT("zero_interval_rejected"),ChangedCell(4,2,TEXT("0")),Result);
        RejectText(TEXT("invalid_contact_rejected"),ChangedCell(4,19,TEXT("2")),Result);
        RejectText(TEXT("reverse_distance_rejected"),ChangedCell(4,3,TEXT("42")),Result);
        RejectText(TEXT("changed_velocity_rejected"),ChangedCell(4,6,TEXT("100")),Result);
        RejectText(TEXT("changed_filter_rejected"),ChangedCell(4,8,TEXT("100")),Result);
        auto Fewer=Lines;Fewer.Pop();RejectText(TEXT("missing_row_rejected"),FString::Join(Fewer,TEXT("\n")),Result);
        auto Bad=Clone();Bad->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("vertical_acceleration_filtered_rms_m_s2"),100);RejectText(TEXT("wrong_summary_rejected"),Text,Bad);
        Bad=Clone();Bad->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("sample_count"),4097);RejectText(TEXT("unbounded_count_rejected"),Text,Bad);
        Bad=Clone();Bad->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"))->SetNumberField(TEXT("measurement_start_x_m"),50);RejectText(TEXT("wrong_window_rejected"),Text,Bad);
        auto RejectFile=[&](const TCHAR* Name,const TSharedPtr<FJsonObject>& Metadata){FCarBumpTrace Invalid;FString Error;const bool R=!FCarBumpTrace::Load(Metadata,Invalid,Error)&&Invalid.Samples.IsEmpty();Check(Name,R);if(R)++Rejected;};
        Bad=Clone();Bad->SetStringField(TEXT("samples_csv"),FPaths::ProjectSavedDir()/TEXT("Tests/outside.samples.csv"));RejectFile(TEXT("wrong_run_path_rejected"),Bad);
        Bad=Clone();Bad->SetStringField(TEXT("samples_digest_md5"),TEXT("00000000000000000000000000000000"));RejectFile(TEXT("changed_checksum_rejected"),Bad);
        Bad=Clone();Bad->SetNumberField(TEXT("sample_schema_version"),3);RejectFile(TEXT("unknown_sample_schema_rejected"),Bad);
        auto Legacy=Clone();Legacy->RemoveField(TEXT("samples_digest_md5"));FCarBumpTrace Old;
        RejectFile(TEXT("missing_current_checksum_rejected"),Legacy);
        Legacy->RemoveField(TEXT("sample_schema_version"));
        TArray<FString> LegacyRows;
        for(const FString& Row:Lines){
            TArray<FString> Cells;
            Row.ParseIntoArray(Cells,TEXT(","),false);
            Cells.SetNum(23);
            LegacyRows.Add(FString::Join(Cells,TEXT(",")).Replace(TEXT("_spring_force_N"),TEXT("_load_N")));
        }
        Check(TEXT("legacy_numeric_checks_still_load"),FCarBumpTrace::Parse(FString::Join(LegacyRows,TEXT("\n")),Legacy,Old,Reason)&&Old.Samples.Num()==Data.Samples.Num());
        auto Moved=Clone();
        Moved->SetStringField(TEXT("samples_csv"),TEXT("/previous-install/")+FPaths::GetCleanFilename(Data.SourcePath));
        FCarBumpTrace Relocated;
        Check(TEXT("relocated_samples_verified"),FCarBumpTrace::Load(Moved,Relocated,Reason)&&Relocated.bChecksumVerified);
        RejectText(TEXT("wrong_tire_load_rejected"),ChangedCell(4,23,TEXT("-100")),Result);
        bool Nearest=true;
        for(double X:{Data.StartX,(Data.StartX+Data.EndX)/2,Data.EndX}){double Best=1.e9;for(const auto& S:Data.Samples)Best=FMath::Min(Best,FMath::Abs(S.X()-X));Nearest&=FMath::Abs(FMath::Abs(Data.Samples[Data.Nearest(X)].X()-X)-Best)<1.e-9;}
        Check(TEXT("distance_cursor_uses_nearest_real_sample"),Nearest);
        C->OpenGarage();C->BenchHistory={Result};C->BenchReference=Result;C->BenchHistorySelection=0;C->bHistoryOpen=true;C->bTraceOpen=false;
        const float Mass=C->VehicleMassKg,Spring=C->RearSpringRate;const int32 Slot=C->SetupSlot,Row=C->SetupRow;
        C->ToggleBenchTrace();Check(TEXT("matching_checked_runs_overlay"),C->bTraceOpen&&C->bTraceOverlay&&!C->TraceB.Samples.IsEmpty());
        const double Cursor=C->TraceCursorX;C->SetupLess();C->NextSetupSlot();C->ToggleTraceRaw();
        Check(TEXT("viewer_controls_do_not_edit_car_or_slot"),C->VehicleMassKg==Mass&&C->RearSpringRate==Spring&&C->SetupSlot==Slot&&C->SetupRow==Row&&C->TraceCorner==1&&C->bTraceRaw&&C->TraceCursorX<=Cursor);
        const double BeforeFine=C->TraceCursorX;C->TraceFineMore();
        Check(TEXT("fine_cursor_uses_25_mm_steps"),FMath::Abs(C->TraceCursorX-BeforeFine-.025)<1.e-9);
        C->TracePeak();double RawPeak=0;for(const auto& S:Data.Samples)RawPeak=FMath::Max(RawPeak,FMath::Abs(S.V[7]));
        Check(TEXT("peak_shortcut_finds_selected_raw_signal"),FMath::Abs(FMath::Abs(Data.Samples[Data.Nearest(C->TraceCursorX)].V[7])-RawPeak)<1.e-9);
        Bad=Clone();Bad->SetStringField(TEXT("samples_digest_md5"),TEXT("00000000000000000000000000000000"));C->BenchReference=Bad;C->RefreshBenchTrace();
        Check(TEXT("invalid_reference_hidden_b_kept"),!C->bTraceOverlay&&!C->TraceB.Samples.IsEmpty()&&C->TraceA.Samples.IsEmpty());
        Bad=Clone();Bad->SetBoolField(TEXT("completed"),false);C->BenchHistory={Bad};C->BenchReference=Result;C->RefreshBenchTrace();
        Check(TEXT("incomplete_b_inspectable_without_overlay"),!C->bTraceOverlay&&!C->TraceB.Samples.IsEmpty());
        C->SetupToggle();Check(TEXT("garage_exit_clears_trace_mode"),!C->bHistoryOpen&&!C->bTraceOpen&&C->bSetupOpen);
    }else Report->SetStringField(TEXT("error"),Reason);
    Report->SetObjectField(TEXT("checks"),Checks);Report->SetNumberField(TEXT("rejected_parser_fixtures"),Rejected);
    Report->SetStringField(TEXT("test"),TEXT("trace"));Report->SetBoolField(TEXT("passed"),Passed);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");IFileManager::Get().MakeDirectory(*Dir,true);FString Path=Dir/TEXT("trace.json");FParse::Value(FCommandLine::Get(),TEXT("CarReportPath="),Path);
    FString Output;auto OutWriter=TJsonWriterFactory<>::Create(&Output);FJsonSerializer::Serialize(Report,OutWriter);FFileHelper::SaveStringToFile(Output,*Path);
    UE_LOG(LogTemp,Display,TEXT("CAR_TEST_RESULT %s"),*Output);FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
}
