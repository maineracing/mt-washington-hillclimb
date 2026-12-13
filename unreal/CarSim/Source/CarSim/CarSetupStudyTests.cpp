#include "CarLab.h"
#include "Dom/JsonObject.h"

void ACarLabGameMode::TickSetupStudyTest(ACarPawn* Car)
{
    using EPhase=FSetupStudy::EPhase;
    const bool Replay=TestName==TEXT("wheel_replay");
    const FName Action=Replay?TEXT("WheelReplay"):TEXT("SkidCompare");
    auto& Run=Car->Study;
    auto Report=MakeShared<FJsonObject>();
    auto Finish=[&](bool Pass){bWroteReport=true;WriteLabTest(TestName,Report,Pass);};
    if(WorkflowStage==0){
        Car->OpenGarage();Car->FrontSpringRate=62000;Car->ApplySetup();
        Car->GarageAction(Action);WorkflowStage=1;return;
    }
    if(WorkflowStage==1){
        if(Elapsed<1)return;
        Car->LeavePresentation();
        if(Run.Active() || !Car->bSetupOpen || Car->bBenchRunning || Car->FrontSpringRate!=62000){Finish(false);return;}
        WorkflowStage=2;return;
    }
    if(WorkflowStage==2){Car->GarageAction(Action);WorkflowStage=3;return;}
    if(Run.Phase==EPhase::Failed || Elapsed>160){Report->SetStringField(TEXT("status"),Run.Status);Finish(false);return;}
    if(Replay){
        if(Run.Phase!=EPhase::Playback || Run.Frame<5)return;
        if(WorkflowStage==3){
            Car->ToggleReplayPause();TimingWait=Run.Frame;WorkflowStage=4;return;
        }
        bool Good=Run.Paused && Run.Frame==int32(TimingWait);
        Car->StepReplayForward();Good &= Run.Frame==int32(TimingWait)+1;
        Car->StepReplayBack();Good &= Run.Frame==int32(TimingWait);
        Car->RestartWheelReplay();Good &= Run.Frame==0 && !Run.Paused;
        Report->SetNumberField(TEXT("samples"),Run.Frames.Num());
        Report->SetNumberField(TEXT("source_duration_s"),Run.Frames.Last().Time-Run.Frames[0].Time);
        TArray<TSharedPtr<FJsonValue>> Peaks;
        for(float Center:Run.BumpXcm){
            float Peak=0,Low=FLT_MAX,High=0;
            for(const auto& Frame:Run.Frames)if(FMath::Abs(Frame.Hub.X-Center)<185){
                Peak=FMath::Max(Peak,Frame.LoadN);
                Low=FMath::Min(Low,Frame.CompressionCm);High=FMath::Max(High,Frame.CompressionCm);
            }
            Good &= Peak>0 && High-Low>.15;
            Peaks.Add(MakeShared<FJsonValueNumber>(Peak));
        }
        Report->SetArrayField(TEXT("front_left_peak_load_n"),Peaks);
        Good &= Run.Frames.Num()>400 && Run.BumpXcm.Num()==3;
        Car->LeavePresentation();Finish(Good && !Run.Active() && Car->bSetupOpen && Car->FrontSpringRate==62000);
    }else if(Run.Phase==EPhase::Results){
        const auto& A=Run.Results[0];const auto& B=Run.Results[1];
        bool Good=A.Valid && B.Valid && FMath::Abs(A.SpeedKmh-B.SpeedKmh)<.2
            && A.OutsideCompressionCm>B.OutsideCompressionCm && A.InsideLoadN>0 && B.InsideLoadN>0;
        for(int32 I=0;I<2;++I){
            const auto& R=Run.Results[I];auto Values=MakeShared<FJsonObject>();
            Values->SetNumberField(TEXT("speed_kmh"),R.SpeedKmh);Values->SetNumberField(TEXT("outside_compression_cm"),R.OutsideCompressionCm);
            Values->SetNumberField(TEXT("inside_load_n"),R.InsideLoadN);Values->SetNumberField(TEXT("roll_deg"),R.RollDeg);
            Report->SetObjectField(I?TEXT("firm"):TEXT("soft"),Values);
        }
        Car->LeavePresentation();Finish(Good && Car->bSetupOpen && Car->FrontSpringRate==62000);
    }
}
