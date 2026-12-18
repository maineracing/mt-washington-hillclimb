#include "CarLab.h"
#include "CarRoadSurface.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif
#include "CarGamepadTest.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "CarMovement.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "GameFramework/PlayerInput.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "InputKeyEventArgs.h"

namespace {
void WriteWorkflowReport(const FString& Name,const TSharedRef<FJsonObject>& Report,bool Passed,bool Exit=true){
    Report->SetStringField(TEXT("test"),Name);Report->SetBoolField(TEXT("passed"),Passed);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");IFileManager::Get().MakeDirectory(*Dir,true);
    FString Path=Dir/(Name+TEXT(".json"));FParse::Value(FCommandLine::Get(),TEXT("CarReportPath="),Path);
    FString Text;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Text));FFileHelper::SaveStringToFile(Text,*Path);
    UE_LOG(LogTemp,Display,TEXT("CAR_TEST_RESULT %s"),*Text);if(Exit)FPlatformMisc::RequestExitWithStatus(false,Passed?0:1);
}
void CheckSkidParser(const TSharedPtr<FJsonObject>& Result,const TSharedRef<FJsonObject>& Checks){
    FCarSkidpadTrace Data;FString Reason,Text,Json;
    const bool Loaded=FCarSkidpadTrace::Load(Result,Data,Reason);Checks->SetBoolField(TEXT("native_samples_load_with_checksum"),Loaded&&Data.bChecksumVerified);
    if(!Loaded){Checks->SetStringField(TEXT("parser_error"),Reason);return;}
    FFileHelper::LoadFileToString(Text,*Data.SourcePath);FJsonSerializer::Serialize(Result.ToSharedRef(),TJsonWriterFactory<>::Create(&Json));
    auto Clone=[&](){TSharedPtr<FJsonObject> O;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),O);return O;};
    TArray<FString> Lines;Text.ParseIntoArrayLines(Lines,true);
    auto Cell=[&](int32 Row,int32 Column,const FString& Value){auto Changed=Lines;TArray<FString> Cells;Changed[Row].ParseIntoArray(Cells,TEXT(","),false);Cells[Column]=Value;Changed[Row]=FString::Join(Cells,TEXT(","));return FString::Join(Changed,TEXT("\n"))+TEXT("\n");};
    auto Reject=[&](const TCHAR* Name,const FString& Changed,const TSharedPtr<FJsonObject>& Metadata){FCarSkidpadTrace Invalid;FString Error;Checks->SetBoolField(Name,!FCarSkidpadTrace::Parse(Changed,Metadata,Invalid,Error)&&Invalid.Samples.IsEmpty());};
    Reject(TEXT("wrong_columns_rejected"),Text.Replace(TEXT("root_x_m"),TEXT("other_x_m")),Result);
    Reject(TEXT("nan_rejected"),Cell(4,18,TEXT("nan")),Result);Reject(TEXT("partial_number_rejected"),Cell(4,18,TEXT("1oops")),Result);
    Reject(TEXT("zero_interval_rejected"),Cell(4,2,TEXT("0")),Result);Reject(TEXT("contact_flag_rejected"),Cell(4,26,TEXT("2")),Result);
    Reject(TEXT("reverse_progress_rejected"),Cell(4,3,TEXT("0")),Result);Reject(TEXT("changed_geometry_rejected"),Cell(4,4,TEXT("100")),Result);
    Reject(TEXT("changed_velocity_rejected"),Cell(4,9,TEXT("100")),Result);Reject(TEXT("changed_acceleration_rejected"),Cell(4,18,TEXT("100")),Result);
    Reject(TEXT("changed_roll_rejected"),Cell(4,20,TEXT("100")),Result);Reject(TEXT("changed_load_rejected"),Cell(4,22,TEXT("1000000")),Result);
    auto Fewer=Lines;Fewer.Pop();Reject(TEXT("missing_row_rejected"),FString::Join(Fewer,TEXT("\n")),Result);
    auto Bad=Clone();Bad->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("speed_mean_kmh"),100);Reject(TEXT("changed_summary_rejected"),Text,Bad);
    Bad=Clone();Bad->GetObjectField(TEXT("metrics"))->SetNumberField(TEXT("sample_count"),8193);Reject(TEXT("excessive_count_rejected"),Text,Bad);
    Bad=Clone();Bad->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"))->SetNumberField(TEXT("warmup_laps"),2);Reject(TEXT("wrong_window_rejected"),Text,Bad);
    Bad=Clone();Bad->GetObjectField(TEXT("metrics"))->RemoveField(TEXT("static_rest_roll_deg"));Reject(TEXT("missing_reference_metadata_rejected"),Text,Bad);
    Bad=Clone();Bad->GetObjectField(TEXT("conditions"))->GetObjectField(TEXT("course"))->SetNumberField(TEXT("roll_std_limit_deg"),1.e-12);Reject(TEXT("steady_state_limit_enforced_beyond_flag"),Text,Bad);
    auto RejectFile=[&](const TCHAR* Name,const TSharedPtr<FJsonObject>& O){FCarSkidpadTrace Invalid;FString Error;Checks->SetBoolField(Name,!FCarSkidpadTrace::Load(O,Invalid,Error)&&Invalid.Samples.IsEmpty());};
    Bad=Clone();Bad->SetStringField(TEXT("samples_csv"),FPaths::ProjectSavedDir()/TEXT("Tests/other.skidpad.csv"));RejectFile(TEXT("wrong_file_path_rejected"),Bad);
    Bad=Clone();Bad->SetStringField(TEXT("samples_digest_md5"),TEXT("00000000000000000000000000000000"));RejectFile(TEXT("changed_checksum_rejected"),Bad);
    Bad=Clone();Bad->RemoveField(TEXT("samples_digest_md5"));RejectFile(TEXT("missing_checksum_rejected"),Bad);
    Bad=Clone();Bad->SetNumberField(TEXT("sample_schema_version"),3);RejectFile(TEXT("unknown_schema_rejected"),Bad);
    auto Moved=Clone();
    Moved->SetStringField(TEXT("samples_csv"),TEXT("/previous-install/")+FPaths::GetCleanFilename(Data.SourcePath));
    FCarSkidpadTrace Relocated;
    Checks->SetBoolField(TEXT("relocated_samples_verified"),FCarSkidpadTrace::Load(Moved,Relocated,Reason)&&Relocated.bChecksumVerified);
    Reject(TEXT("wrong_tire_load_rejected"),Cell(4,30,TEXT("-100")),Result);
    bool Nearest=true;for(double Percent:{0.,25.,50.,75.,100.}){double Best=1.e9;for(const auto& S:Data.Samples)Best=FMath::Min(Best,FMath::Abs(S.LapPercent-Percent));Nearest&=FMath::Abs(FMath::Abs(Data.Samples[Data.Nearest(Percent)].LapPercent-Percent)-Best)<1.e-9;}
    Checks->SetBoolField(TEXT("cursor_selects_nearest_real_sample"),Nearest);
}
}

void ACarLabGameMode::TickWorkflowTest(ACarPawn* C){
    if(WorkflowStage==0){
        C->RefreshBenchHistory();C->bHistoryIncludeBatch=true;C->OpenGarage();C->RestoreBaseline();
        if(TestName==TEXT("skid_trace"))C->StartSkidpadOppositeTest();else C->GarageAction(TEXT("SkidpadTest"));
        WorkflowStage=1;return;
    }
    if(C->bBenchRunning)return;
    const auto B=C->LastBenchResult;
    if(B.IsValid()&&!B->GetObjectField(TEXT("execution_timing"))->GetBoolField(TEXT("clock_restored")))return;
    if(!B.IsValid()||!B->GetBoolField(TEXT("completed"))){auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("error"),C->GarageMessage);bWroteReport=true;WriteWorkflowReport(TestName,R,false);return;}
    if(WorkflowStage==1&&TestName==TEXT("workflow")){
        WorkflowReference=B;WorkflowReferencePath=C->BenchReportPath;C->OpenGarage();C->GarageAction(TEXT("HistoryPin"));
        for(int32 I=0;I<5;++I)C->GarageAction(TEXT("Inc5"));
        C->GarageAction(TEXT("SkidpadTest"));WorkflowStage=2;return;
    }
    bWroteReport=true;auto Report=MakeShared<FJsonObject>(),Checks=MakeShared<FJsonObject>();
    Report->SetStringField(TEXT("source_result_json"),C->BenchReportPath);
    if(WorkflowReference.IsValid())Report->SetStringField(TEXT("reference_result_json"),WorkflowReferencePath);
    CheckSkidParser(B,Checks);
    C->OpenGarage();
    if(TestName==TEXT("workflow")){
        Checks->SetBoolField(TEXT("garage_shortcut_pins_original_result"),C->BenchReference==WorkflowReference);
        Checks->SetBoolField(TEXT("garage_rear_spring_adjustment_applied"),C->RearSpringRate==75000&&WorkflowReference->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"))->GetNumberField(TEXT("rear_spring_n_m"))==50000&&B->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"))->GetNumberField(TEXT("rear_spring_n_m"))==75000);
        C->GarageAction(TEXT("History"));
        Checks->SetBoolField(TEXT("new_result_selected_as_b"),C->SelectedBenchResult().IsValid()&&C->SelectedBenchResult()->GetStringField(TEXT("run_id"))==B->GetStringField(TEXT("run_id")));
    }else{C->BenchHistory={B};C->BenchHistorySelection=0;C->BenchReference=B;C->bHistoryOpen=true;}
    FString Reason;Checks->SetBoolField(TEXT("same_protocol_conditions_comparable"),C->AreBenchResultsComparable(C->BenchReference,B,Reason));
    C->GarageAction(TEXT("Trace"));Checks->SetBoolField(TEXT("checked_skidpad_ab_overlay_opens"),C->bTraceOpen&&C->bSkidTrace&&C->bTraceOverlay&&!C->SkidTraceA.Samples.IsEmpty()&&!C->SkidTraceB.Samples.IsEmpty());
    const float Mass=C->VehicleMassKg,Spring=C->RearSpringRate;const int32 Slot=C->SetupSlot,Corner=C->TraceCorner;const bool Raw=C->bTraceRaw;
    C->TraceCursorX=50;C->SetupMore();C->TraceFineMore();C->NextSetupSlot();C->ToggleTraceRaw();
    Checks->SetBoolField(TEXT("skid_cursor_steps_1_and_point1_percent"),FMath::Abs(C->TraceCursorX-51.1)<1.e-9);
    Checks->SetBoolField(TEXT("plot_controls_do_not_edit_setup_or_bump_options"),C->VehicleMassKg==Mass&&C->RearSpringRate==Spring&&C->SetupSlot==Slot&&C->TraceCorner==Corner&&C->bTraceRaw==Raw);
    C->TraceCursorX=100;C->SetupMore();const bool Upper=C->TraceCursorX==100;C->TraceCursorX=0;C->SetupLess();Checks->SetBoolField(TEXT("cursor_clamps_at_lap_bounds"),Upper&&C->TraceCursorX==0);
    C->TracePeak();double Peak=0;for(const auto& S:C->SkidTraceB.Samples)Peak=FMath::Max(Peak,FMath::Abs(S.V[18]));
    Checks->SetBoolField(TEXT("home_finds_b_lateral_peak"),!C->SkidTraceB.Samples.IsEmpty()&&FMath::Abs(FMath::Abs(C->SkidTraceB.Samples[C->SkidTraceB.Nearest(C->TraceCursorX)].V[18])-Peak)<1.e-9);
    const auto OriginalReference=C->BenchReference;FString Json;FJsonSerializer::Serialize(OriginalReference.ToSharedRef(),TJsonWriterFactory<>::Create(&Json));
    TSharedPtr<FJsonObject> Bad;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Bad);Bad->SetStringField(TEXT("samples_digest_md5"),TEXT("00000000000000000000000000000000"));C->BenchReference=Bad;C->RefreshBenchTrace();
    Checks->SetBoolField(TEXT("bad_a_hidden_with_valid_b_retained"),!C->bTraceOverlay&&C->SkidTraceA.Samples.IsEmpty()&&!C->SkidTraceB.Samples.IsEmpty());
    Bad->GetObjectField(TEXT("conditions"))->SetNumberField(TEXT("turn_sign"),-B->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign")));C->RefreshBenchTrace();
    Checks->SetBoolField(TEXT("opposite_turn_overlay_rejected"),!C->bTraceOverlay&&!C->SkidTraceB.Samples.IsEmpty());C->BenchReference=OriginalReference;
    C->ToggleBenchTrace();C->GarageAction(TEXT("HistoryLoad"));
    Checks->SetBoolField(TEXT("recorded_b_setup_load_returns_to_garage"),C->bSetupOpen&&!C->bHistoryOpen&&!C->bTraceOpen&&C->RearSpringRate==Spring);
    C->GarageAction(TEXT("AI"));Checks->SetBoolField(TEXT("garage_ai_handoff_on_circuit"),C->IsAIDriving()&&C->bOnCircuit&&!C->bSetupOpen&&C->CameraBoom->SocketOffset.IsNearlyZero());
    C->ToggleAI();Checks->SetBoolField(TEXT("ai_hands_back_to_human"),!C->IsAIDriving()&&C->bOnCircuit&&!C->bSetupOpen);
    C->OpenGarage();C->GarageAction(TEXT("Human"));Checks->SetBoolField(TEXT("garage_human_handoff"),!C->IsAIDriving()&&C->bOnCircuit&&!C->bSetupOpen&&C->CameraBoom->SocketOffset.IsNearlyZero());
    C->OpenGarage();C->GarageAction(TEXT("Pad"));Checks->SetBoolField(TEXT("pad_handoff_clears_garage_camera_offset"),!C->IsAIDriving()&&!C->bOnCircuit&&!C->bSetupOpen&&C->CameraBoom->SocketOffset.IsNearlyZero());
    bool Pass=true;for(const auto& Pair:Checks->Values)Pass&=Pair.Value->Type==EJson::Boolean&&Pair.Value->AsBool();
    Report->SetObjectField(TEXT("checks"),Checks);WriteWorkflowReport(TestName,Report,Pass);
}

void ACarLabGameMode::FinishControllerTest(ACarPawn* C){
    if(WorkflowReference){
        if(C->bReportPending && Elapsed<30.f)return;
        bWroteReport=true;
        auto Checks=WorkflowReference->GetObjectField(TEXT("checks"));
        Checks->SetBoolField(TEXT("report_saved"),!C->bReportPending &&
            IFileManager::Get().FileExists(*FPaths::ChangeExtension(C->TelemetryPath,TEXT("html"))));
        bool Passed=true;
        for(const auto& Pair:Checks->Values)Passed&=Pair.Value->AsBool();
        WriteWorkflowReport(TestName,WorkflowReference.ToSharedRef(),Passed);
        return;
    }
    auto Report=MakeShared<FJsonObject>(),Checks=MakeShared<FJsonObject>();
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* Client=GetWorld()->GetGameViewport();
    auto* Viewport=Client ? Client->GetGameViewport() : nullptr;
    if(!PC||!PC->PlayerInput||!C->InputComponent||!Viewport){WriteWorkflowReport(TestName,Report,false);return;}
    TArray<UInputComponent*> Stack={C->InputComponent};
    float RT=0,LT=0,Stick=0,GearStick=0;
    auto Inject=[&](const FKey& Key,EInputEvent Type,float Value=1){PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Type,Value,1));};
    auto Process=[&](){
        CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_RightY,GearStick);
        Inject(EKeys::Gamepad_RightTriggerAxis,IE_Axis,RT);Inject(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,LT);Inject(EKeys::Gamepad_LeftX,IE_Axis,Stick);
        Stack.SetNum(1);
        if(C->QuickPage!=ACarPawn::EQuickPage::Closed) Stack.Add(C->QuickInput.Get());
        PC->PlayerInput->ProcessInputStack(Stack,1.f/60,GetWorld()->IsPaused());
    };
    auto Key=[&](const FKey& K,EInputEvent Type){Inject(K,Type,Type==IE_Released?0:1);Process();};
    auto Tap=[&](const FKey& K){Key(K,IE_Pressed);Key(K,IE_Released);};
    auto Check=[&](const TCHAR* Name,bool Passed){Checks->SetBoolField(Name,Passed);};
    C->DrivePad();C->bTestMode=false;
    RT=.45f;LT=.35f;Stick=.5f;Process();
    Check(TEXT("native_gamepad_throttle"),FMath::IsNearlyEqual(C->Throttle,.45f,.01f));
    Check(TEXT("native_gamepad_brake"),FMath::IsNearlyEqual(C->Brake,.35f,.01f));
    Check(TEXT("native_gamepad_steering"),C->Steering>.2f&&C->Steering<.6f);
    Key(EKeys::W,IE_Pressed);Check(TEXT("keyboard_throttle_with_controller"),C->Throttle>.99f);
    Key(EKeys::W,IE_Released);Check(TEXT("keyboard_release_keeps_trigger"),FMath::IsNearlyEqual(C->Throttle,.45f,.01f));
    RT=0;Key(EKeys::W,IE_Pressed);Process();Check(TEXT("neutral_controller_keeps_keyboard_throttle"),C->Throttle>.99f);Key(EKeys::W,IE_Released);
    Key(EKeys::S,IE_Pressed);Check(TEXT("keyboard_brake_with_controller"),C->Brake>.99f);Key(EKeys::S,IE_Released);
    Key(EKeys::D,IE_Pressed);Check(TEXT("keyboard_steering_with_controller"),C->Steering>.99f);Key(EKeys::D,IE_Released);
    Check(TEXT("keyboard_release_keeps_stick"),C->Steering>.2f);
    LT=0;Stick=.1f;Process();Check(TEXT("stick_dead_zone"),FMath::IsNearlyZero(C->Steering));
    Stick=0;Process();Check(TEXT("released_axes_return_to_zero"),FMath::IsNearlyZero(C->Throttle)&&FMath::IsNearlyZero(C->Brake)&&FMath::IsNearlyZero(C->Steering));
    Key(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed);Check(TEXT("controller_handbrake"),C->Movement()->GetHandbrakeInput());
    Key(EKeys::SpaceBar,IE_Pressed);Key(EKeys::Gamepad_FaceButton_Bottom,IE_Released);
    Check(TEXT("controller_release_keeps_keyboard_handbrake"),C->Movement()->GetHandbrakeInput());
    Key(EKeys::SpaceBar,IE_Released);Check(TEXT("both_handbrakes_released"),!C->Movement()->GetHandbrakeInput());
    Key(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed);Key(EKeys::SpaceBar,IE_Pressed);Key(EKeys::SpaceBar,IE_Released);
    Check(TEXT("keyboard_release_keeps_controller_handbrake"),C->Movement()->GetHandbrakeInput());Key(EKeys::Gamepad_FaceButton_Bottom,IE_Released);
    Tap(EKeys::Gamepad_FaceButton_Right);Check(TEXT("controller_reverse"),C->bReverse);Tap(EKeys::Q);Check(TEXT("keyboard_reverse_still_works"),!C->bReverse);
    Tap(EKeys::Gamepad_FaceButton_Top);
    Check(TEXT("controller_camera"),C->DriveView==ECarDriveView::Hood && C->CameraBoom->TargetArmLength==0 && !C->CameraBoom->bEnableCameraLag);
    Tap(EKeys::C);Check(TEXT("keyboard_cockpit_camera"),C->DriveView==ECarDriveView::Cockpit && C->CameraBoom->GetRelativeLocation().Equals(C->DriverEye()) && C->CameraBoom->TargetArmLength==0);
    Tap(EKeys::C);Check(TEXT("keyboard_overhead_camera"),C->DriveView==ECarDriveView::Overhead && C->CameraBoom->TargetArmLength>900);
    Tap(EKeys::C);Check(TEXT("keyboard_chase_camera"),C->DriveView==ECarDriveView::Chase);
    Tap(EKeys::C);
    C->SetControls(1,0,1);Tap(EKeys::Gamepad_FaceButton_Left);Check(TEXT("controller_reset"),C->Throttle==0&&C->Steering==0);
    C->bTestMode=true;
    Tap(EKeys::Gamepad_Special_Right);Check(TEXT("controller_opens_garage"),C->bSetupOpen);
    Check(TEXT("garage_uses_inspection_camera"),C->CameraBoom->TargetArmLength>900 && !C->CameraBoom->SocketOffset.IsNearlyZero());
    C->DriveTrack();
    Check(TEXT("circuit_restores_hood_camera"),C->DriveView==ECarDriveView::Hood && C->CameraBoom->TargetArmLength==0);
    C->OpenGarage();
    const int32 Row=C->SetupRow;Tap(EKeys::Gamepad_DPad_Down);Check(TEXT("controller_selects_setup_parameter"),C->SetupRow==(Row+1)%ACarPawn::GarageRowCount);Tap(EKeys::Gamepad_DPad_Up);
    Tap(EKeys::F6);Check(TEXT("f6_opens_tire_telemetry"),C->bWheelTelemetryOpen);
    Tap(EKeys::F6);Check(TEXT("f6_closes_tire_telemetry"),!C->bWheelTelemetryOpen);
    Tap(EKeys::PageDown);
    Check(TEXT("telemetry_review"),C->QuickPage==ACarPawn::EQuickPage::Controls && C->bReportPending);
    const bool InitialRate=C->bLogEveryFrame;
    C->QuickAction(TEXT("QuickRate"));
    Check(TEXT("telemetry_frame_rate"),C->bLogEveryFrame!=InitialRate);
    C->QuickAction(TEXT("QuickRate"));
    C->CloseQuickMenu();
    const float Mass=C->VehicleMassKg;C->SetupRow=0;Tap(EKeys::Gamepad_DPad_Right);Check(TEXT("controller_adjusts_setup"),C->VehicleMassKg>Mass);Tap(EKeys::Gamepad_DPad_Left);Check(TEXT("controller_restores_setup_value"),C->VehicleMassKg==Mass);
    Key(EKeys::LeftShift,IE_Pressed);
    Tap(EKeys::Right);
    Check(TEXT("setup_shift_mass_step"),C->VehicleMassKg==Mass+100);
    Tap(EKeys::Left);
    Key(EKeys::LeftShift,IE_Released);
    Key(EKeys::Right,IE_Pressed);
    Key(EKeys::Right,IE_Repeat);
    Key(EKeys::Right,IE_Repeat);
    Key(EKeys::Right,IE_Released);
    Check(TEXT("setup_bounded_repeat"),C->VehicleMassKg==Mass+40);
    Tap(EKeys::Left);Tap(EKeys::Left);
    Check(TEXT("setup_repeat_restored"),C->VehicleMassKg==Mass);
    C->SetupRow=ACarPawn::TireTypeRow;
    Tap(EKeys::Gamepad_DPad_Right);
    Check(TEXT("controller_selects_street"),C->TireType==ECarTire::Street);
    Tap(EKeys::Gamepad_DPad_Right);
    Check(TEXT("controller_selects_dirt"),C->TireType==ECarTire::Dirt);
    Tap(EKeys::Gamepad_DPad_Right);
    Check(TEXT("controller_wraps_to_racing"),C->TireType==ECarTire::Racing);
    C->SetupRow=ACarPawn::TractionRow;
    Tap(EKeys::Gamepad_DPad_Left);
    Tap(EKeys::Gamepad_DPad_Down);
    Tap(EKeys::Gamepad_DPad_Left);
    Check(TEXT("controller_adjusts_driver_aids"),C->DriverAids.Traction==ECarAssist::High && C->DriverAids.ABS==ECarAssist::Medium);
    Tap(EKeys::Gamepad_DPad_Right);
    Tap(EKeys::Gamepad_DPad_Up);
    Tap(EKeys::Gamepad_DPad_Right);
    Check(TEXT("controller_restores_driver_aids"),C->DriverAids.Traction==ECarAssist::Auto && C->DriverAids.ABS==ECarAssist::High);
    const int32 Revision=C->SetupRevision;
    const int32 OldEngine=C->EngineVolume, OldTires=C->TireVolume;
    C->SetupRow=0;Tap(EKeys::Gamepad_DPad_Up);Tap(EKeys::Gamepad_DPad_Left);
    C->GarageAction(FName(*FString::Printf(TEXT("Dec%d"),ACarPawn::EngineVolumeRow)));
    const int32 SavedEngine=C->EngineVolume,SavedTires=C->TireVolume;
    C->EngineVolume=C->TireVolume=-1;C->LoadAudioPreferences();
    Check(TEXT("audio_controls_persist_independently"),C->EngineVolume==FMath::Max(0,OldEngine-10)&&C->TireVolume==FMath::Max(0,OldTires-10)
        &&C->EngineVolume==SavedEngine&&C->TireVolume==SavedTires&&C->SetupRevision==Revision);
    if (SavedEngine!=OldEngine) C->GarageAction(FName(*FString::Printf(TEXT("Inc%d"),ACarPawn::EngineVolumeRow)));
    if (SavedTires!=OldTires) C->GarageAction(FName(*FString::Printf(TEXT("Inc%d"),ACarPawn::TireVolumeRow)));
    C->SetupRow=0;
    const int32 Slot=C->SetupSlot;Tap(EKeys::Gamepad_RightThumbstick);Check(TEXT("controller_changes_setup_slot"),C->SetupSlot==(Slot+1)%C->SlotCount);
    Tap(EKeys::Insert);Tap(EKeys::Gamepad_DPad_Down);Tap(EKeys::Gamepad_FaceButton_Left);
    if(C->bConfirmSave)Tap(EKeys::Gamepad_FaceButton_Left);
    Check(TEXT("controller_saves_slot"),C->QuickPage==ACarPawn::EQuickPage::Setups && C->SetupSlot==3 && !C->SlotDetails[3].IsEmpty());
    C->DirtBalance=EDirtBalance::Loose;
    Tap(EKeys::Gamepad_FaceButton_Left);
    Check(TEXT("confirm_before_replace"),C->bConfirmSave);
    Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_loads_slot"),!C->bConfirmSave && C->DirtBalance==EDirtBalance::Sport);
    Tap(EKeys::Gamepad_FaceButton_Right);
    Tap(EKeys::Gamepad_RightShoulder);Check(TEXT("controller_focuses_menu"),C->bControllerMenuOpen&&C->ControllerMenuSelection==1);
    Tap(EKeys::Gamepad_FaceButton_Right);Check(TEXT("controller_cancels_menu_without_navigating"),!C->bControllerMenuOpen&&C->bSetupOpen);
    Tap(EKeys::Gamepad_LeftShoulder);Check(TEXT("controller_menu_wraps_to_exit"),C->bControllerMenuOpen&&C->ControllerMenuSelection==ACarPawn::ControllerMenuCount-1);
    Tap(EKeys::Gamepad_LeftShoulder);Tap(EKeys::Gamepad_LeftShoulder);
    Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_telemetry_button"),GetWorld()->IsPaused() && C->QuickPage==ACarPawn::EQuickPage::Controls && C->bReportPending);
    C->CloseQuickMenu();
    Tap(EKeys::Gamepad_LeftShoulder);
    Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_opens_picker"),C->QuickPage==ACarPawn::EQuickPage::Tracks && GetWorld()->IsPaused());
    Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_activates_menu_destination"),!C->bSetupOpen&&C->bOnCircuit&&!C->bControllerMenuOpen&&!C->bControllerHandbrakeHeld&&!C->Movement()->GetHandbrakeInput());
    Tap(EKeys::Tab);Check(TEXT("keyboard_navigation_still_works"),C->bSetupOpen);Tap(EKeys::Gamepad_FaceButton_Bottom);Check(TEXT("controller_drives_from_garage"),C->bOnCircuit&&!C->bSetupOpen);
    Key(EKeys::SpaceBar,IE_Pressed);Tap(EKeys::Two);
    Check(TEXT("keyboard_starts_limit_ai"),C->CircuitDriver==ECarCircuitDriver::Limit&&!C->Movement()->GetHandbrakeInput());
    Key(EKeys::SpaceBar,IE_Released);Tap(EKeys::Q);
    Check(TEXT("ai_remains_in_forward_gear"),!C->bReverse);
    Tap(EKeys::Two);Check(TEXT("keyboard_releases_limit_ai"),!C->IsAIDriving()&&C->bOnCircuit);
    Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("gamepad_selects_limit_ai"),C->CircuitDriver==ECarCircuitDriver::Limit);
    Tap(EKeys::Gamepad_Special_Left);Check(TEXT("controller_opens_history"),C->bHistoryOpen);Tap(EKeys::Gamepad_FaceButton_Right);Check(TEXT("controller_returns_from_history"),C->bSetupOpen&&!C->bHistoryOpen);
    Tap(EKeys::Gamepad_RightShoulder);Tap(EKeys::Gamepad_FaceButton_Bottom);
    Tap(EKeys::Gamepad_DPad_Right);Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_starts_rally"),C->OnRally());
    Tap(EKeys::Escape);
    Check(TEXT("picker_keeps_current_track"),C->TrackChoice==1 && GetWorld()->IsPaused());
    Tap(EKeys::Gamepad_RightShoulder);
    Check(TEXT("controller_opens_controls"),C->QuickPage==ACarPawn::EQuickPage::Controls);
    Tap(EKeys::Gamepad_FaceButton_Right);
    Check(TEXT("controls_resume_rally"),!GetWorld()->IsPaused() && C->OnRally() && !C->bReverse);
    Key(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed);
    Check(TEXT("rally_controller_handbrake"),C->Movement()->GetHandbrakeInput());
    Tap(EKeys::SpaceBar);
    Check(TEXT("rally_controller_retains_handbrake"),C->Movement()->GetHandbrakeInput());
    Key(EKeys::Gamepad_FaceButton_Bottom,IE_Released);
    Check(TEXT("rally_handbrake_released"),!C->Movement()->GetHandbrakeInput());
    Tap(EKeys::Gamepad_Special_Right);
    Tap(EKeys::Gamepad_LeftShoulder);Tap(EKeys::Gamepad_LeftShoulder);Tap(EKeys::Gamepad_FaceButton_Bottom);
    Check(TEXT("controller_menu_starts_hill_in_cockpit"),C->HillCourse && !C->bSetupOpen && C->DriveView==ECarDriveView::Cockpit);
    Tap(EKeys::Gamepad_RightThumbstick);
    Check(TEXT("controller_menu_returns_to_chase"),C->HillCourse && C->DriveView==ECarDriveView::Chase);
    Tap(EKeys::Gamepad_DPad_Down);
    Check(TEXT("sequential_at_grid"),C->bHillSequential&&!C->Movement()->GetUseAutoGears());
    C->bTestMode=false;
    Tap(EKeys::Gamepad_LeftShoulder);
    Check(TEXT("bumper_opens_menu_in_sequential"),C->bControllerMenuOpen&&C->Movement()->GetTargetGear()==1);
    GearStick=CarGamepadTest::StickBack;Process();
    Tap(EKeys::Gamepad_FaceButton_Right);
    Check(TEXT("held_stick_after_menu_ignored"),!C->bControllerMenuOpen&&C->Movement()->GetTargetGear()==1);
    GearStick=0.f;Process();
    GearStick=.35f*CarGamepadTest::StickBack;Process();
    Tap(EKeys::Gamepad_DPad_Right);
    Check(TEXT("stick_drift_and_dpad_do_not_shift"),C->Movement()->GetTargetGear()==1);
    RT=.45f;LT=.35f;GearStick=CarGamepadTest::StickForward;Process();
    Check(TEXT("sequential_keeps_trigger_axes"),!C->bControllerMenuOpen&&!C->bReverse &&
        FMath::IsNearlyEqual(C->Throttle,.45f,.01f)&&FMath::IsNearlyEqual(C->Brake,.35f,.01f));
    // These input events run in one frame, before Chaos reports a current
    // gear for the newly spawned car. The hill drive checks actual shifts.
    Check(TEXT("viewport_stick_forward_is_negative"),C->InputComponent->GetAxisValue("GearStick")<-.99f);
    Check(TEXT("stick_forward_at_grid_keeps_first"),C->Movement()->GetTargetGear()==1);
    RT=LT=GearStick=0;Process();
    GearStick=CarGamepadTest::StickBack;Process();
    Check(TEXT("viewport_stick_back_is_positive"),C->InputComponent->GetAxisValue("GearStick")>.99f);
    GearStick=0.f;Process();
    Check(TEXT("viewport_stick_center_rearms"),!C->bGearStickHeld);
    C->bTestMode=true;
    Tap(EKeys::Gamepad_FaceButton_Left);
    Check(TEXT("restart_keeps_sequential"),!C->Movement()->GetUseAutoGears()&&C->Movement()->GetTargetGear()==1);
    Tap(EKeys::Gamepad_Special_Right);
    Check(TEXT("garage_still_automatic"),C->bSetupOpen&&C->Movement()->GetUseAutoGears());
    Tap(EKeys::Gamepad_FaceButton_Top);
    Check(TEXT("reenter_keeps_sequential"),C->HillCourse&&!C->Movement()->GetUseAutoGears());
    Tap(EKeys::Backslash);
    Check(TEXT("keyboard_restores_auto"),C->Movement()->GetUseAutoGears()&&!C->bHillSequential);
    Report->SetObjectField(TEXT("checks"),Checks);Report->SetStringField(TEXT("limits"),TEXT("Right stick through the scene viewport. Other inputs through PlayerInput. Bluetooth hardware delivery requires live verification."));
    WorkflowReference=Report;
}

// Exercise rendered hit boxes, including cancellation and the real quit path.
// Desktop event delivery remains a separate live-input check.
void ACarLabGameMode::TickMenuTest(ACarPawn* C){
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* HUD=PC?Cast<ACarLabHUD>(PC->GetHUD()):nullptr;
    if(!HUD||Elapsed>20){bWroteReport=true;WriteWorkflowReport(TestName,MakeShared<FJsonObject>(),false);return;}
    if(WorkflowStage==0){
        SetTickableWhenPaused(true);
        C->OpenGarage();WorkflowReference=MakeShared<FJsonObject>();
        FJsonSerializer::Serialize(C->SetupJson(),TJsonWriterFactory<>::Create(&WorkflowReferencePath));
        WorkflowStage=-2;return;
    }
    if(Elapsed<2)return;
    if(WorkflowStage==-32 && C->bReportPending)return;
    if((WorkflowStage==9||WorkflowStage==11)&&GetWorld()->GetTimeSeconds()<TimingWait)return;
    int32 W=0,H=0;PC->GetViewportSize(W,H);
    const float Scale=ACarLabHUD::LayoutScale(W,H,C->bSetupOpen);
    auto Click=[&](const TCHAR* Name,float X){
        const bool Registered=HUD->GetHitBoxWithName(FName(Name))!=nullptr;
        const float Fit=FName(Name)==TEXT("MenuExit")?1.f:FMath::Min(1.f,(W/Scale-110.f)/1424.f);
        const bool Dispatched=Registered&&HUD->UpdateAndDispatchHitBoxClickEvents(FVector2D(X*Fit,22)*Scale,IE_Pressed);
        WorkflowReference->SetBoolField(FString(Name)+TEXT("_hit_box"),Registered&&Dispatched);
    };
    auto Check=[&](const TCHAR* Name,bool Value){WorkflowReference->SetBoolField(Name,Value);};
    auto ClickAt=[&](const TCHAR* Name,FVector2D Position){
        return HUD->GetHitBoxWithName(FName(Name)) && HUD->UpdateAndDispatchHitBoxClickEvents(Position,IE_Pressed);
    };
    auto QuickClick=[&](const TCHAR* Name,float L,float T){
        const float Fit=FMath::Min(W/1100.f,H/706.f);
        return ClickAt(Name,FVector2D(W*.5f+(L-500)*Fit,H*.5f+(T-320)*Fit));
    };
    switch(WorkflowStage++){
    case -2: {
        const int32 Paint=C->GetMesh()->GetMaterialIndex(TEXT("Paint_Body"));
        const int32 Cage=C->GetMesh()->GetMaterialIndex(TEXT("Midnight_CageSteel"));
        Check(TEXT("rounded_shell_and_hardware_use_original_rig"),C->Exterior->GetStaticMesh()&&C->WheelHardware->GetSkeletalMeshAsset()
            &&C->WheelHardware->LeaderPoseComponent.Get()==C->GetMesh()&&!C->Exterior->IsCollisionEnabled()
            &&Paint!=INDEX_NONE&&!C->GetMesh()->IsMaterialSectionShown(Paint,0)
            &&Cage!=INDEX_NONE&&C->GetMesh()->IsMaterialSectionShown(Cage,0));
        bool DriverReady=true;
        for(const auto* Part : {C->DriverBody.Get(),C->SteeringWheel.Get(),C->UpperArm[0].Get(),
                                C->UpperArm[1].Get(),C->Forearm[0].Get(),C->Forearm[1].Get()})
            DriverReady &= Part && Part->GetStaticMesh() && !Part->IsCollisionEnabled();
        Check(TEXT("driver_and_wheel_are_cosmetic"),DriverReady && C->DriverBody->GetAttachParent()==C->GetMesh()
            && C->SteeringWheel->GetAttachParent()==C->DriverBody);
        Check(TEXT("tire_window_defaults_closed"),!C->bWheelTelemetryOpen);
        const auto Expected=C->ExpectedStaticLoadsN();
        bool Settled=true;
        for(int32 I=0;I<4;++I){
            const auto S=C->ReadCorner(I);
            const float Rate=I<2?C->FrontSpringRate:C->RearSpringRate;
            Settled &= S.Valid&&S.InContact&&FMath::Abs(S.LoadN-Expected[I])<Expected[I]*.1f
                &&FMath::Abs(S.CompressionCm-100*S.LoadN/Rate)<.35f;
        }
        Check(TEXT("measured_corner_loads_and_compressions_match_static_setup"),Settled);
        // Button centers can be clickable even when adjacent rows overlap.
        // Scan the registered targets down all three columns of the right panel.
        TArray<const FHUDHitBox*> Hits;
        TSet<FName> Buttons;
        int32 Ambiguous=0;
        for (int32 Offset : {55,150,262}) {
            const double X=W-(342-Offset)*Scale;
            for (int32 Y=FMath::CeilToInt(ACarLabHUD::MenuBarHeight*Scale);Y<H;++Y) {
                HUD->GetHitBoxesAtCoordinates(FVector2D(X,Y+.5),Hits);
                if (Hits.Num()>1) ++Ambiguous;
                for (const auto* Hit : Hits) Buttons.Add(Hit->GetName());
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Garage targets at %dx%d: %d buttons, %d ambiguous pixels"),
            W,H,Buttons.Num(),Ambiguous);
        Check(TEXT("garage_targets_separate"),Buttons.Num()>=19 && Ambiguous==0);
        {
            using namespace CarRoadSurface;
            const TCHAR* Dry=Label(FName(TEXT("PM_OffRoad")));
            Check(TEXT("surface_material_labels"),FString(Dry)==TEXT("soil") &&
                FString(Label(FName(TEXT("PM_LooseGravel"))))==TEXT("gravel") &&
                FString(Label(FName(TEXT("PM_Asphalt"))))==TEXT("paved") &&
                FString(Label(NAME_None))==TEXT("unknown"));
            Check(TEXT("surface_pad_boundary"),FString(PadLabel(.5f,false,Dry))==TEXT("soil") &&
                FString(PadLabel(.5001f,false,Dry))==TEXT("water") &&
                FString(PadLabel(.5f,true,Dry))==TEXT("snow") &&
                FString(PadLabel(.5001f,true,Dry))==TEXT("ice"));
        }
        Check(TEXT("garage_setup_clean"),!C->SetupModified());
        const auto InitialTire=C->TireType;
        C->TireType=InitialTire==ECarTire::Street ? ECarTire::Dirt : ECarTire::Street;
        Check(TEXT("garage_setup_dirty"),C->SetupModified());
        C->TireType=InitialTire;
        Check(TEXT("garage_setup_reverted"),!C->SetupModified());
#if PLATFORM_WINDOWS
        C->ToggleWheelPanel();
        Check(TEXT("garage_wheel_modal"),C->WinWheel && C->WinWheel->FocusedButton()==TEXT("Back") && C->WheelMenuInput);
        C->QuickKey(EKeys::Escape);
        Check(TEXT("garage_wheel_cancel"),C->WinWheel && C->WinWheel->FocusedButton().IsNone() && C->bSetupOpen);
#endif
        // Telemetry replaces the estimates panel containing the three quick choices.
        if (W/Scale>=1350) {
            const float TireY=(ACarLabHUD::MenuBarHeight+99)*Scale;
            Check(TEXT("garage_direct_tire_selection"),
                ClickAt(TEXT("FitTire1"),FVector2D(W-519*Scale,TireY)) && C->TireType==ECarTire::Street &&
                ClickAt(TEXT("FitTire2"),FVector2D(W-426*Scale,TireY)) && C->TireType==ECarTire::Dirt &&
                ClickAt(TEXT("FitTire0"),FVector2D(W-612*Scale,TireY)) && C->TireType==ECarTire::Racing);
        }
        Click(TEXT("MenuTires"),986);
        Check(TEXT("tire_window_opens_in_garage"),C->bWheelTelemetryOpen&&C->bSetupOpen);
        const float PanelHeight=H/Scale-ACarLabHUD::MenuBarHeight;
        const float ButtonY=22+527*FMath::Min(1.f,(PanelHeight-44)/856.f);
        Check(TEXT("garage_button_starts_walkthrough"),ClickAt(TEXT("Tour"),FVector2D(W/Scale-177,ACarLabHUD::MenuBarHeight+ButtonY+20)*Scale) && C->Tour.Active);
        break;
    }
    case -1: {
        const float TourScale=FMath::Min(W/1440.f,H/770.f);
        Check(TEXT("end_tour_button_returns_to_garage"),ClickAt(TEXT("EndTour"),FVector2D(W-101*TourScale,20*TourScale)) && !C->Tour.Active && C->bSetupOpen);
        WorkflowStage=-6;
        break;
    }
    case -6: {
        const float RowH=FMath::Min(31.f,(H/Scale-ACarLabHUD::MenuBarHeight-307)/C->GarageRowCount);
        Check(TEXT("garage_setting_tip"),ClickAt(TEXT("Tip15"),FVector2D(100,ACarLabHUD::MenuBarHeight+151+15.5f*RowH)*Scale)
            && C->SetupRow==C->BiasRow && !C->SetupTip(C->SetupRow).IsEmpty());
        auto Adjust=[&](bool Increase,int32 Row) {
            const float RowHeight=FMath::Min(31.f,(H/Scale-ACarLabHUD::MenuBarHeight-307)/C->GarageRowCount);
            const float Y=ACarLabHUD::MenuBarHeight+(Row>=C->TractionRow?174:151)+(Row+.5f)*RowHeight;
            const FString Name=FString::Printf(TEXT("%s%d"),Increase ? TEXT("Inc") : TEXT("Dec"),Row);
            return ClickAt(*Name,FVector2D(Increase ? 347 : 308,Y)*Scale);
        };
        Check(TEXT("garage_bias_buttons"),Adjust(false,C->BiasRow) && C->FrontBiasPct>0 && Adjust(true,C->BiasRow));
        C->GarageAction(TEXT("BiasAuto"));
        Check(TEXT("garage_tire_buttons"),
            Adjust(false,C->TireTypeRow) && C->TireType==ECarTire::Dirt &&
            Adjust(true,C->TireTypeRow) && C->TireType==ECarTire::Racing);
        Check(TEXT("garage_driver_aid_buttons"),
            Adjust(false,C->TractionRow) && Adjust(false,C->ABSRow) &&
            C->DriverAids.Traction==ECarAssist::High && C->DriverAids.ABS==ECarAssist::Medium &&
            Adjust(true,C->TractionRow) && Adjust(true,C->ABSRow) &&
            C->DriverAids.Traction==ECarAssist::Auto && C->DriverAids.ABS==ECarAssist::High);
        Check(TEXT("garage_transmission_selector"),
            ClickAt(TEXT("HillTransmission"),FVector2D(480*Scale,H-132*Scale)) && C->bHillSequential);
        Check(TEXT("garage_cockpit_button_starts_hill"),
            ClickAt(TEXT("HillCockpit"),FVector2D(W-450*Scale,H-146*Scale)) && C->HillCourse && !C->bSetupOpen && C->DriveView==ECarDriveView::Cockpit);
        break;
    }
    case -5: {
        Check(TEXT("cockpit_starts_sequential"),!C->Movement()->GetUseAutoGears());
        Check(TEXT("dash_transmission_selector"),
            ClickAt(TEXT("HillTransmission"),FVector2D(218*Scale,H-106*Scale)) && C->Movement()->GetUseAutoGears());
        C->Hill.Time=12.;
        Click(TEXT("MenuCockpit"),1245);
        Check(TEXT("camera_menu_preserves_stage"),C->HillCourse && C->Hill.Time==12. && C->DriveView==ECarDriveView::Chase);
        {
            auto Saved=C->SetupJson();
            auto Alternate=C->SetupJson();
            Alternate->SetStringField(TEXT("car"),TEXT("Lab"));
            Check(TEXT("hill_load_changes_car_and_grid"),C->LoadSetupJson(Alternate) && !C->UsesRaceCar() &&
                C->Hill.HoldingGrid && C->Hill.Time==0. && !CastChecked<UCarMovement>(C->Movement())->bMidnight2026);
            Check(TEXT("hill_load_restores_car"),C->LoadSetupJson(Saved) && C->UsesRaceCar());
        }
        Click(TEXT("MenuCockpit"),1245);
        Click(TEXT("MenuGarage"),247);
        break;
    }
    case -4:
        Check(TEXT("garage_chase_button_starts_hill"),
            ClickAt(TEXT("HillChase"),FVector2D(W-610*Scale,H-146*Scale)) && C->HillCourse && !C->bSetupOpen && C->DriveView==ECarDriveView::Chase);
        break;
    case -3:
        C->Hill.Started=true;
        C->Hill.HoldingGrid=false;
        C->Hill.RejoinM=10.;
        C->SetActorTransform(C->HillCourse->Grid(4),false,nullptr,ETeleportType::TeleportPhysics);
        C->AddActorWorldOffset(C->GetActorRightVector()*500.,false,nullptr,ETeleportType::TeleportPhysics);
        WorkflowStage=-7;
        break;
    case -7:
        Check(TEXT("click_rejoin_at_departure"),ClickAt(TEXT("HillRejoin"),FVector2D(W-160*Scale,H-48*Scale))
            && C->Hill.HoldingRejoin && C->Hill.DistanceM==10. && C->Hill.Recoveries==1);
        C->SetControls(.2f,0,0);
        WorkflowStage=-8;
        break;
    case -8:
        Check(TEXT("rejoin_brake_releases_on_throttle"),!C->Hill.HoldingRejoin);
        Click(TEXT("MenuGarage"),247);
        WorkflowStage=1;
        break;
    case 1:
        Check(TEXT("garage_help_button"),ClickAt(TEXT("MenuHelp"),FVector2D(W-97*Scale,(ACarLabHUD::MenuBarHeight+45)*Scale))
            && C->QuickPage==ACarPawn::EQuickPage::Help);
        C->CloseQuickMenu();
        Click(TEXT("MenuTracks"),400);WorkflowStage=-20;break;
    case -20:
        Check(TEXT("picker_opens_setups"),QuickClick(TEXT("QuickSetups"),450,80) && C->QuickPage==ACarPawn::EQuickPage::Setups);
        break;
    case -19:
        Check(TEXT("slot_save_click"),QuickClick(TEXT("QuickSlot5"),645,405) && C->SetupSlot==5 &&
            QuickClick(TEXT("QuickSave"),640,510) && !C->SlotDetails[5].IsEmpty());
        C->DirtBalance=EDirtBalance::Loose;
        Check(TEXT("slot_load_click"),QuickClick(TEXT("QuickLoad"),840,510) && C->DirtBalance==EDirtBalance::Sport);
        Check(TEXT("startup_click"),QuickClick(TEXT("QuickStartup"),350,604) && C->StartupSlot==5);
        Check(TEXT("rename_click"),QuickClick(TEXT("QuickRename"),110,600) && C->NameEditor.IsValid());
        WorkflowStage=-30;break;
    case -30:
        if(C->NameEditor){
            C->NameEditor->SetText(FText::FromString(TEXT("Winter practice")));
            FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::Enter,FModifierKeysState(),0,false,0,0));
        }
        Check(TEXT("rename_committed"),!C->NameEditor && C->SlotSummary[5]==TEXT("Winter practice"));
        C->EndRenameSetup();
        Check(TEXT("help_tab"),QuickClick(TEXT("QuickHelp"),700,76) && C->QuickPage==ACarPawn::EQuickPage::Help);
        break;
    case -29:
        Check(TEXT("help_topic"),QuickClick(TEXT("QuickTopic1"),140,231) && C->HelpTopic==1);
        QuickClick(TEXT("QuickTracks"),130,76);
        WorkflowStage=-18;break;
    case -18:
        Check(TEXT("picker_drives_dirt_pad"),QuickClick(TEXT("QuickVenue4"),340,405) &&
            QuickClick(TEXT("QuickDrive"),830,510) && C->bDirtPad && !GetWorld()->IsPaused());
        break;
    case -17:
        Click(TEXT("MenuTracks"),400);WorkflowStage=-25;break;
    case -25:
        Check(TEXT("picker_drives_winter_pad"),QuickClick(TEXT("QuickVenue5"),695,405) &&
            QuickClick(TEXT("QuickDrive"),830,510) && C->OnSnow() && !GetWorld()->IsPaused());
        break;
    case -24:
        Check(TEXT("jump_shortcut"),ClickAt(TEXT("MenuJump"),FVector2D(W-210*Scale,(ACarLabHUD::MenuBarHeight+234)*Scale)) &&
            C->DirtSite && FMath::Abs(C->GetActorLocation().Y-C->DirtSite->GetActorLocation().Y+3800.)<1.);
        Click(TEXT("MenuTracks"),400);break;
    case -23:
        Check(TEXT("presets_tab"),QuickClick(TEXT("QuickPresets"),640,78) && C->QuickPage==ACarPawn::EQuickPage::Presets);
        break;
    case -22:
        Check(TEXT("snow_preset_applied"),QuickClick(TEXT("QuickPreset3"),690,315) && QuickClick(TEXT("QuickApply"),830,510)
            && C->FrontBiasPct==58 && C->DirtBalance==EDirtBalance::Stable && C->TireType==ECarTire::Dirt && C->OnSnow() && !GetWorld()->IsPaused());
        break;
    case -21:
        C->LoadSetup();
        Check(TEXT("preset_keeps_saved_slot"),C->FrontBiasPct==0 && C->DirtBalance==EDirtBalance::Sport && C->OnSnow());
        Click(TEXT("MenuTracks"),400);WorkflowStage=-12;break;
    case -12:
        Check(TEXT("track_picker_paused"),GetWorld()->IsPaused() && C->QuickPage==ACarPawn::EQuickPage::Tracks);
        Check(TEXT("pause_menu_telemetry"),QuickClick(TEXT("QuickReview"),682,592) &&
            C->QuickPage==ACarPawn::EQuickPage::Controls && GetWorld()->IsPaused());
        C->OpenTracks();
        Check(TEXT("pick_rally_wear"),QuickClick(TEXT("QuickVenue1"),650,180));
        WorkflowStage=-33;break;
    case -33:
        Check(TEXT("toggle_road_wear"),C->bRoadWear && QuickClick(TEXT("QuickWear"),152,509) && !C->bRoadWear);
        C->QuickKey(EKeys::Gamepad_FaceButton_Left);
        Check(TEXT("controller_road_wear"),C->bRoadWear && GetWorld()->IsPaused());
        WorkflowStage=-31;break;
    case -31:
        Check(TEXT("human_circuit"),QuickClick(TEXT("QuickVenue0"),200,180) && QuickClick(TEXT("QuickDrive"),830,510) &&
            !C->bSetupOpen && C->bOnCircuit && !C->bDirtPad && !C->IsAIDriving());
        Check(TEXT("tire_window_keeps_driving_preference"),C->bWheelTelemetryOpen);
        WorkflowStage=-11;break;
    case -11:
        Click(TEXT("MenuTires"),986);Check(TEXT("close_tire_window_while_driving"),!C->bWheelTelemetryOpen&&C->bOnCircuit);
        Click(TEXT("MenuTelemetry"),1135);
        Check(TEXT("driving_telemetry_request"),GetWorld()->IsPaused() &&
            C->QuickPage==ACarPawn::EQuickPage::Controls && C->bReportPending);
        C->CloseQuickMenu();
        WorkflowStage=-32;break;
    case -32:
        Check(TEXT("driving_telemetry_report"),
            IFileManager::Get().FileExists(*FPaths::ChangeExtension(C->TelemetryPath,TEXT("html"))));
        Click(TEXT("MenuControls"),560);WorkflowStage=-10;break;
    case -10:
        Check(TEXT("gentle_handbrake_selected"),QuickClick(TEXT("QuickLever0"),480,447) &&
            CastChecked<UCarMovement>(C->Movement())->RallyBrakeLevel==0);
        C->QuickKey(EKeys::Gamepad_DPad_Right);
        Check(TEXT("controller_restores_normal"),CastChecked<UCarMovement>(C->Movement())->RallyBrakeLevel==1);
#if PLATFORM_WINDOWS
        Check(TEXT("open_wheel_while_paused"),QuickClick(TEXT("QuickWheel"),820,510) && GetWorld()->IsPaused());
        WorkflowStage=-15;break;
    case -15:
        Check(TEXT("wheel_panel_drawn"),HUD->GetHitBoxWithName(TEXT("Back"))!=nullptr);
        C->QuickKey(EKeys::Down);
        Check(TEXT("wheel_keyboard_next"),C->WinWheel && C->WinWheel->FocusedButton()==TEXT("Wheel"));
        C->QuickKey(EKeys::Gamepad_DPad_Up);
        Check(TEXT("wheel_controller_previous"),C->WinWheel && C->WinWheel->FocusedButton()==TEXT("Back"));
        C->QuickKey(EKeys::Gamepad_FaceButton_Bottom);
        WorkflowStage=-16;break;
    case -16:
        Check(TEXT("wheel_back_to_controls"),HUD->GetHitBoxWithName(TEXT("QuickWheel"))!=nullptr && GetWorld()->IsPaused());
#endif
        Check(TEXT("controls_pause_and_resume"),C->QuickPage==ACarPawn::EQuickPage::Controls && GetWorld()->IsPaused() &&
            QuickClick(TEXT("QuickBack"),845,65) && !GetWorld()->IsPaused() && C->bOnCircuit);
        WorkflowStage=2;break;
    case 2:
        Click(TEXT("MenuAI"),650);Check(TEXT("ai_circuit"),C->IsAIDriving()&&C->bOnCircuit);C->CompletedLaps=3;break;
    case 3:
        Click(TEXT("MenuAI"),650);Check(TEXT("active_ai_does_not_toggle_or_reset"),C->IsAIDriving()&&C->CompletedLaps==3);
        Click(TEXT("MenuLimit"),763);Click(TEXT("MenuLimit"),763);
        Check(TEXT("limit_handoff_keeps_lap"),C->CircuitDriver==ECarCircuitDriver::Limit&&C->CompletedLaps==3);break;
    case 4:
        Click(TEXT("MenuTracks"),400);WorkflowStage=-14;break;
    case -14:
        Check(TEXT("human_handoff_retains_laps"),QuickClick(TEXT("QuickDrive"),830,510) && !C->IsAIDriving() && C->CompletedLaps==3);
        WorkflowStage=5;break;
    case 5:
        Click(TEXT("MenuTracks"),400);WorkflowStage=-13;break;
    case -13:
        Check(TEXT("dynamics_pad"),QuickClick(TEXT("QuickVenue3"),680,300) && QuickClick(TEXT("QuickDrive"),830,510) &&
            !C->bSetupOpen&&!C->bOnCircuit&&!C->HillCourse&&!C->IsAIDriving());
        WorkflowStage=6;break;
    case 6:
        Click(TEXT("MenuHistory"),879);Check(TEXT("history_from_driving"),C->bSetupOpen&&C->bHistoryOpen);break;
    case 7:
        Click(TEXT("MenuHistory"),879);Check(TEXT("active_history_stays_open"),C->bHistoryOpen);
        C->bTraceOpen=true;break;
    case 8:
        Click(TEXT("MenuGarage"),247);Check(TEXT("garage_closes_history_and_trace"),C->bSetupOpen&&!C->bHistoryOpen&&!C->bTraceOpen);
        C->StartBench();TimingWait=GetWorld()->GetTimeSeconds()+.25f;break;
    case 9:
        Check(TEXT("experiment_started"),C->bBenchRunning&&C->IsExperimentClockActive());
        Click(TEXT("MenuHistory"),879);
        Check(TEXT("navigation_retains_cancelled_experiment"),!C->bBenchRunning&&C->bHistoryOpen&&C->LastBenchResult.IsValid()&&!C->LastBenchResult->GetBoolField(TEXT("completed")));break;
    case 10:
        Check(TEXT("cancel_restores_clock"),!C->IsExperimentClockActive()&&FApp::UseFixedTimeStep()==bTimingInitialFixed&&FApp::GetFixedDeltaTime()==TimingInitialDelta);
        if(C->LastBenchResult.IsValid()){
            const auto Timing=C->LastBenchResult->GetObjectField(TEXT("execution_timing"));
            Check(TEXT("cancel_restores_physics_after_measured_ticks"),Timing->GetBoolField(TEXT("physics_mode_restored"))&&Timing->GetNumberField(TEXT("tick_count"))>0);
        }
        Check(TEXT("cursor_and_native_clicks_enabled"),PC->bShowMouseCursor&&PC->bEnableClickEvents);
        {FString Setup;FJsonSerializer::Serialize(C->SetupJson(),TJsonWriterFactory<>::Create(&Setup));Check(TEXT("navigation_keeps_setup"),Setup==WorkflowReferencePath);}
        Click(TEXT("MenuGarage"),247);C->StartBench();TimingWait=GetWorld()->GetTimeSeconds()+.25f;break;
    default:
        Check(TEXT("exit_available_during_experiment"),C->bBenchRunning&&HUD->GetHitBoxWithName(TEXT("MenuExit"))!=nullptr);
        {bool Passed=true;for(const auto& Pair:WorkflowReference->Values)Passed&=Pair.Value->AsBool();
        auto Report=MakeShared<FJsonObject>();Report->SetObjectField(TEXT("checks"),WorkflowReference);
        Report->SetStringField(TEXT("limits"),TEXT("Rendered HUD hit-box dispatch; physical mouse event delivery is not simulated."));
        bWroteReport=true;WriteWorkflowReport(TestName,Report,Passed,false);
        if(Passed)Click(TEXT("MenuExit"),W/Scale-61);else FPlatformMisc::RequestExitWithStatus(false,1);}
        break;
    }
}

void ACarLabGameMode::TickPreview(ACarPawn* C){
    // Exercise actual steering and the change to the driver's eye at 30 fps.
    if (FParse::Param(FCommandLine::Get(),TEXT("CarDriverViews"))) {
        if (WorkflowStage==0) {
            C->DrivePad();
            C->bShowForces=false;
            GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD=false;
            C->CameraBoom->bEnableCameraLag=C->CameraBoom->bEnableCameraRotationLag=false;
            C->CameraBoom->SetRelativeLocation(FVector(-2,-34,98));
            C->CameraBoom->SetRelativeRotation(FRotator(-9,-86,0));
            C->CameraBoom->TargetArmLength=92;
            C->Camera->SetFieldOfView(76);
            WorkflowStage=1;
        }
        if (Elapsed<2.f) return;
        if (WorkflowStage>240) {
            bWroteReport=true;
            FPlatformMisc::RequestExitWithStatus(false,0);
            return;
        }
        if (WorkflowStage==121) {
            C->DriveView=ECarDriveView::Cockpit;
            C->ApplyCameraView();
        }
        const float Turn=FMath::Sin((WorkflowStage-1)*PI/60.f);
        C->SetControls(.115f,0.f,.78f*Turn);
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("driver_%04d.png"),WorkflowStage++),false,false);
        return;
    }
    // Matched views of the live shell, including its fit around the moving
    // wheels. Save to the active test user's screenshot directory.
    const bool bOrbit=FParse::Param(FCommandLine::Get(),TEXT("CarBodyOrbit"));
    if (bOrbit || FParse::Param(FCommandLine::Get(),TEXT("CarBodyViews"))) {
        if (WorkflowStage==0) {
            if (FParse::Param(FCommandLine::Get(),TEXT("CarBodyDaylight"))) C->DrivePad();
            else C->OpenGarage();
            C->bShowForces=false;
            GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD=false;
            C->CameraBoom->bEnableCameraLag=C->CameraBoom->bEnableCameraRotationLag=false;
            C->CameraBoom->SocketOffset=FVector::ZeroVector;
            WorkflowStage=1;
        }
        struct FAngle { const TCHAR* File; float Yaw,Pitch,Distance,X,Z,Fov,Y=0; };
        static constexpr FAngle Views[]={
            {TEXT("angle"),145,-10,766,27,70,41}, {TEXT("face"),180,-4,613,115,68,33},
            {TEXT("wing"),114,-6,744,36,70,43}, {TEXT("hood"),210,-26,525,123,72,41},
            {TEXT("detail"),207,-8,478,162,61,34},
            {TEXT("rear"),35,-9,815,-49,80,43}, {TEXT("mount"),42,-8,387,-201,121,37},
            {TEXT("driver"),112,-5,320,0,105,32,-34}, {TEXT("side"),88,-4,300,0,102,31,-34},
            {TEXT("cabin"),-86,-9,92,-2,98,76,-34}};
        constexpr int32 OrbitFrames=240;
        if (WorkflowStage>(bOrbit ? OrbitFrames : int32(UE_ARRAY_COUNT(Views)))) {
            bWroteReport=true;
            FPlatformMisc::RequestExitWithStatus(false,0);
            return;
        }
        FAngle V;
        if (bOrbit) {
            const float T=float(WorkflowStage-1)/(OrbitFrames-1);
            const float Sweep=.5f-.5f*FMath::Cos(PI*T);
            const float Close=FMath::Square(FMath::Sin(PI*Sweep));
            V={nullptr,113+119*Sweep,-7-7*Sweep,790-173*Close,26+85*Close,69,42-7*Close};
        } else V=Views[WorkflowStage-1];
        C->CameraBoom->TargetArmLength=V.Distance;
        C->CameraBoom->SetRelativeLocation(FVector(V.X,V.Y,V.Z));
        C->CameraBoom->SetRelativeRotation(FRotator(V.Pitch,V.Yaw,0));
        C->Camera->SetFieldOfView(V.Fov);
        if (Elapsed>(WorkflowStage==1 ? 1.5f : (bOrbit ? 0.f : .55f))) {
            const FString Path=bOrbit ? FString::Printf(TEXT("body_%04d.png"),WorkflowStage)
                                      : FString(V.File)+TEXT(".png");
            FScreenshotRequest::RequestScreenshot(Path,false,false);
            ++WorkflowStage;
            Elapsed=0;
        }
        return;
    }
    if(WorkflowStage==0){
        C->OpenGarage();FString Mode;FParse::Value(FCommandLine::Get(),TEXT("CarPreview="),Mode);
        auto Read=[&](const TCHAR* Key){FString Path,Text;TSharedPtr<FJsonObject> O;if(FParse::Value(FCommandLine::Get(),Key,Path)&&FFileHelper::LoadFileToString(Text,*Path))FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),O);return C->IsBenchResultValid(O)?O:nullptr;};
        const auto A=Read(TEXT("CarPreviewA=")),B=Read(TEXT("CarPreviewB="));
        if(B.IsValid()){C->LastBenchResult=B;C->LoadSetupJson(B->GetObjectField(TEXT("setup")));C->BenchHistory=A.IsValid()?TArray<TSharedPtr<FJsonObject>>{B,A}:TArray<TSharedPtr<FJsonObject>>{B};C->bHistoryIncludeBatch=true;C->BenchHistorySelection=0;C->BenchReference=A.IsValid()?A:B;}
        if(Mode==TEXT("history")||Mode==TEXT("skidpad")||Mode==TEXT("bump_trace")){
            if(!B.IsValid()){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
            C->bHistoryOpen=true;
            if(Mode!=TEXT("history")){
                C->ToggleBenchTrace();
                const bool Ready=Mode==TEXT("skidpad") ? C->bSkidTrace && !C->SkidTraceB.Samples.IsEmpty()
                    : !C->bSkidTrace && !C->TraceB.Samples.IsEmpty();
                if(!Ready||(A.IsValid()&&!C->bTraceOverlay)){
                    bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;
                }
            }
        }
        else if(Mode==TEXT("hill") || Mode==TEXT("hill_cockpit")){
            if(FParse::Param(FCommandLine::Get(),TEXT("CarHillSequential")))C->ToggleTransmission();
            C->DriveHillClimb();
            if(!C->HillCourse){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
            if(Mode==TEXT("hill_cockpit"))C->ToggleCockpit();
            int32 PracticeGate=0;
            if (FParse::Value(FCommandLine::Get(),TEXT("CarHillPractice="),PracticeGate)) {
                C->StagePractice(PracticeGate-1);
            }
            int32 StationM=0;
            if(FParse::Value(FCommandLine::Get(),TEXT("CarHillStation="),StationM) && StationM>0){
                const int32 I=FMath::Clamp(FMath::RoundToInt(StationM*(C->HillCourse->Road.Num()-1)/C->HillCourse->DistanceM),0,C->HillCourse->Road.Num()-2);
                C->SetActorTransform(C->HillCourse->Grid(I),false,nullptr,ETeleportType::TeleportPhysics);
                C->Hill.Segment=I;
                if (FParse::Param(FCommandLine::Get(),TEXT("CarHillPreviewRejoin"))) {
                    C->Hill.Started=true;
                    C->Hill.HoldingGrid=false;
                    C->Hill.UpdatePosition(*C->HillCourse,C->HillCourse->Road[I],0.);
                    C->AddActorWorldOffset(C->GetActorRightVector()*410.,false,nullptr,ETeleportType::TeleportPhysics);
                    C->Movement()->SetHandbrakeInput(true);
                } else if (FParse::Param(FCommandLine::Get(),TEXT("CarHillPreviewHUD"))) C->Hill.Started=true;
                else if(auto* HUD=GetWorld()->GetFirstPlayerController()->GetHUD())HUD->bShowHUD=false;
            }
        }
        else if(Mode==TEXT("rally") || Mode==TEXT("rally_drive") || Mode==TEXT("rally_lap") || Mode==TEXT("rally_prints")){
            C->DriveRally();
            if(!C->OnRally()){FPlatformMisc::RequestExitWithStatus(false,2);return;}
            if(Mode==TEXT("rally_drive") || Mode==TEXT("rally_lap"))C->SelectCircuitDriver(ECarCircuitDriver::Test);
            if(Mode==TEXT("rally_lap"))WorkflowStage=33;
            if(C->IsAIDriving() && FParse::Param(FCommandLine::Get(),TEXT("CarPreviewSoil")))
                WorkflowStage=Mode==TEXT("rally_lap") ? 35 : 34;
            if(FParse::Param(FCommandLine::Get(),TEXT("CarFixedRoad")))C->SetRoadWear(false);
            if(Mode==TEXT("rally_prints")){
                // Drive outside the pre-existing grooves and return to the
                // same camera as the fresh road, clearing transient decals.
                C->AddActorWorldOffset(C->GetActorRightVector()*210.,false,nullptr,ETeleportType::TeleportPhysics);
                DriveStart=C->GetActorLocation();
                C->Movement()->SetHandbrakeInput(false);
                Elapsed=0;
                int32 Passes=1;
                FParse::Value(FCommandLine::Get(),TEXT("CarPasses="),Passes);
                WorkflowStage=40+FMath::Clamp(Passes,1,10);
            }
        }
        else if(Mode==TEXT("jump") || Mode==TEXT("winter") || Mode==TEXT("dirt") || Mode==TEXT("bank") || Mode==TEXT("puddle")){
            C->TireType=ECarTire::Dirt;C->StartDirtPad(Mode==TEXT("winter"));
            if(C->DirtSite && Mode!=TEXT("dirt"))C->SetActorLocation(C->DirtSite->GetActorLocation()+
                (Mode==TEXT("bank")?FVector(16500,13000,240):Mode==TEXT("jump")?FVector(5100,-3800,15):FVector(-14200,10500,15)),false,nullptr,ETeleportType::TeleportPhysics);
            if(Mode==TEXT("bank")) C->SetControls(0,1,0);
        }
        else if(Mode==TEXT("setups")){
            C->SetupSlot=0;C->ApplyPreset(2);C->SaveSetup();C->RenameSetup(TEXT("Mini Rally / Forest loop"));
            C->SetupSlot=1;C->ApplyPreset(0);C->SaveSetup();
            C->SetupSlot=2;C->ApplyPreset(3);C->SaveSetup();C->RenameSetup(TEXT("Winter pad / Ice practice"));C->ToggleStartupSetup();
        }
        else if(Mode==TEXT("presets"))C->PresetChoice=3;
        else if(Mode==TEXT("airborne")){
            C->ApplyPreset(5);
            C->DriveDirtPad();
            C->JumpStart();
            C->DriveView=ECarDriveView::Overhead;
            C->ApplyCameraView();
            C->CameraBoom->bEnableCameraLag=false;
            C->CameraBoom->SetRelativeLocation(FVector(0,0,15));
            C->CameraBoom->SetRelativeRotation(FRotator(-8,-51,0));
            C->CameraBoom->TargetArmLength=1230;
            C->Camera->SetFieldOfView(64);
            WorkflowStage=2;
        }
        else if(Mode==TEXT("limit")){C->SelectCircuitDriver(ECarCircuitDriver::Limit);}
        else if(Mode==TEXT("track")){C->DriveTrack();C->ToggleAI();}
        else if(Mode==TEXT("skid_comparison"))C->StartSkidComparison();
        else if(Mode==TEXT("ghost")){
            bGhostPreview=true;
            C->SelectCircuitDriver(ECarCircuitDriver::Limit);
            if(!C->Ghost.Enabled)C->ToggleLapGhost();
        }
        else if(Mode==TEXT("wheel_replay"))C->StartWheelReplay();
        else if(Mode==TEXT("comparison"))C->StartSpringComparison();
        else if(Mode==TEXT("cockpit")){C->SelectCircuitDriver(ECarCircuitDriver::Limit);C->DriveView=ECarDriveView::Cockpit;C->ApplyCameraView();}
        else if(Mode==TEXT("hood")||Mode==TEXT("tires")){C->StartSkidpadTest();if(!C->IsSkidpadExperimentActive()){FPlatformMisc::RequestExitWithStatus(false,2);return;}if(Mode==TEXT("hood"))C->CameraToggle();else C->ToggleWheelTelemetry();}
        else if(Mode!=TEXT("garage") && Mode!=TEXT("tracks") && Mode!=TEXT("controls") && Mode!=TEXT("help")){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
        if(FParse::Param(FCommandLine::Get(),TEXT("CarPreviewControllerMenu")))C->ControllerMenuNext();
        if(FParse::Param(FCommandLine::Get(),TEXT("CarPreviewTires")))C->ToggleWheelTelemetry();
        const FString Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("../../previews"));
        FParse::Value(FCommandLine::Get(),TEXT("CarPreviewPath="),PreviewPath);PreviewPath=FPaths::ConvertRelativePathToFull(PreviewPath);
        if(!PreviewPath.EndsWith(TEXT(".png"))||!FPaths::IsUnderDirectory(PreviewPath,Root)){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
        if(!WorkflowStage)WorkflowStage=1;
    }
    const float CaptureTime=C->CircuitDriver==ECarCircuitDriver::Limit?17.f:C->IsSkidpadExperimentActive()?8.5f:C->OnRally()?(C->IsAIDriving()?12.f:6.f):2.f;
    const bool Comparing=C->SpringComparison.Active;
    bool Ready=Comparing?(C->SpringComparison.Pass==1 && C->SpringComparison.TrackM>328.f):Elapsed>CaptureTime;
    if(C->HillCourse)Ready=Elapsed>8.f;
    if(WorkflowStage==33)Ready=C->CompletedLaps>0 && C->CurrentLapTime>12.f;
    if(WorkflowStage==34 || WorkflowStage==35)
        Ready=C->CompletedLaps>=WorkflowStage-34 && C->TrackProgress>.45f && C->TrackProgress<.60f;
    if(WorkflowStage>40 && WorkflowStage<=50 && C->OnRally()){
        Ready=false;
        const float Speed=C->Movement()->GetForwardSpeed()*.01f;
        C->SetControls(Elapsed>.7f ? FMath::Clamp((13.f-Speed)*.25f,0.f,.6f) : 0.f,0,0);
        if(FVector::Dist2D(DriveStart,C->GetActorLocation())>5700.){
            C->SetControls(0,0,0);
            C->ResetCar();
            Elapsed=0;
            if(--WorkflowStage>40){
                C->AddActorWorldOffset(C->GetActorRightVector()*210.,false,nullptr,ETeleportType::TeleportPhysics);
                C->Movement()->SetHandbrakeInput(false);
                DriveStart=C->GetActorLocation();
            }
        }else if(Elapsed>15.f){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
    }
    if(WorkflowStage==2 && C->bDirtPad){
        const float Speed=C->Movement()->GetForwardSpeed()*.01f;
        C->SetControls(Elapsed>.75f ? FMath::Clamp((26.f-Speed)*.3f,0.f,1.f) : 0.f,0,0);
        Ready=C->FlightTime>.51f;
    }
    if(bGhostPreview){
        if(WorkflowStage==1 && C->Ghost.Best.IsSet()){
            C->EngineTorqueNm=200;
            C->DriveTrack();C->SelectCircuitDriver(ECarCircuitDriver::Limit);
            C->DriveView=ECarDriveView::Hood;C->ApplyCameraView();
            WorkflowStage=2;
            return;
        }
        Ready=WorkflowStage==2 && C->Ghost.Visible && C->Ghost.HasChange && C->Ghost.Delta>.2f;
    }
    if(C->Study.Active()){
        const auto& Study=C->Study;
        if(Study.Phase==FSetupStudy::EPhase::Failed){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,2);return;}
        Ready=Study.Phase==FSetupStudy::EPhase::Results ||
            (Study.IsReplay() && Study.Frames.IsValidIndex(Study.Frame) && Study.Frames[Study.Frame].Hub.X>=Study.BumpXcm[1]);
    }
    if(Ready && !bPreviewRequested && C->OnRally() && FParse::Param(FCommandLine::Get(),TEXT("CarRoadDetail")) && WorkflowStage!=39){
        C->DriveView=ECarDriveView::Overhead;
        C->ApplyCameraView();
        C->CameraBoom->bEnableCameraLag=false;
        C->CameraBoom->bDoCollisionTest=false;
        C->CameraBoom->SetRelativeLocation(FVector(870,201,170));
        C->CameraBoom->SetRelativeRotation(FRotator(-30,0,0));
        C->CameraBoom->TargetArmLength=0;
        C->Camera->SetFieldOfView(77);
        if(auto* HUD=GetWorld()->GetFirstPlayerController()->GetHUD())HUD->bShowHUD=false;
        WorkflowStage=39;
        Elapsed=0;
        return;
    }
    if(Ready&&!bPreviewRequested){
        FString Mode;FParse::Value(FCommandLine::Get(),TEXT("CarPreview="),Mode);
        if(Mode==TEXT("tracks") || Mode==TEXT("controls") || Mode==TEXT("setups") || Mode==TEXT("presets") || Mode==TEXT("help")) {
            SetTickableWhenPaused(true);
            if(Mode==TEXT("tracks")) { C->OpenTracks(); C->TrackChoice=FParse::Param(FCommandLine::Get(),TEXT("CarRallyMenu")) ? 1 : 4; }
            else if(Mode==TEXT("setups")) C->OpenSetups();
            else if(Mode==TEXT("presets")) C->OpenPresets();
            else if(Mode==TEXT("help")) { C->MenuAction(TEXT("MenuHelp")); C->HelpTopic=1; }
            else C->OpenControls();
        }
        FScreenshotRequest::RequestScreenshot(PreviewPath,false,false);bPreviewRequested=true;return;
    }
    if(bPreviewRequested&&IFileManager::Get().FileSize(*PreviewPath)>0){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,0);}
    else if(Elapsed>(WorkflowStage>=33 && WorkflowStage<=35?220.f:C->Study.Active()?155.f:bGhostPreview || Comparing?90.f:30.f)){bWroteReport=true;FPlatformMisc::RequestExitWithStatus(false,3);}
}
