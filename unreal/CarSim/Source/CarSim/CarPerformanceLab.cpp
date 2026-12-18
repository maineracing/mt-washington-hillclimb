#include "CarPerformanceLab.h"
#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "RenderTimer.h"
#include "Serialization/JsonSerializer.h"
#include <atomic>

namespace
{
    std::atomic<uint64> VehicleCycles{0};
    double TelemetryMs=0; // Game thread only.
    constexpr int32 Warmup=60;
}

void FCarPerformanceLab::AddVehicleCycles(uint64 Cycles)
{
    VehicleCycles.fetch_add(Cycles,std::memory_order_relaxed);
}

void FCarPerformanceLab::AddTelemetryTime(double Seconds)
{
    TelemetryMs+=Seconds*1000.;
}

void FCarPerformanceLab::Sample(ACarPawn& Car)
{
    const double Now=FPlatformTime::Seconds();
    const uint64 Cycles=VehicleCycles.exchange(0,std::memory_order_relaxed);
    if(Tick==0){
        Frames.Reserve(8192);
        FParse::Value(FCommandLine::Get(),TEXT("CarPerfDistance="),TargetM);
        Info=MakeShared<FJsonObject>();
        Info->SetNumberField(TEXT("startup_s"),Now-GStartTime);
        Info->SetNumberField(TEXT("warmup"),Warmup);
        Info->SetNumberField(TEXT("step_s"),FApp::UseFixedTimeStep()?FApp::GetFixedDeltaTime():0.);
        Info->SetStringField(TEXT("engine"),FEngineVersion::Current().ToString());
        Info->SetStringField(TEXT("cpu"),FPlatformMisc::GetCPUBrand());
        Info->SetStringField(TEXT("gpu"),GRHIAdapterName);
        Info->SetStringField(TEXT("rhi"),GDynamicRHI?GDynamicRHI->GetName():TEXT(""));
    }else if(Tick==1){
        // First complete tick interval includes the synchronous venue setup.
        Info->SetNumberField(TEXT("entry_ms"),1000.*(Now-Last));
        Info->SetObjectField(TEXT("setup"),Car.SetupJson());
        Info->SetBoolField(TEXT("wear"),Car.bRoadWear);
        Info->SetStringField(TEXT("route"),Car.HillRouteKey);
        int32 W=0,H=0;
        Car.GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
        Info->SetNumberField(TEXT("width"),W);
        Info->SetNumberField(TEXT("height"),H);
    }else if(Tick>Warmup){
        Frames.Add(FFrame{1000.*(Now-Last),FPlatformTime::ToMilliseconds(GGameThreadTime),
            FPlatformTime::ToMilliseconds(GRenderThreadTime),FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
            FPlatformTime::ToMilliseconds64(Cycles),TelemetryMs});
    }
    if(Tick%60==0)
        PeakBytes=FMath::Max<uint64>(PeakBytes,FPlatformMemory::GetStats().UsedPhysical);
    TelemetryMs=0;
    Last=Now;
    ++Tick;
}

void FCarPerformanceLab::Save() const
{
    // Format and write only after the measurement window closes.
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Tests");
    Info->SetNumberField(TEXT("peak_mib"),PeakBytes/1048576.);
    Info->SetNumberField(TEXT("frames"),Frames.Num());
    FString Csv=TEXT("frame_ms,game_ms,render_ms,gpu_ms,vehicle_ms,telemetry_ms\n");
    for(const FFrame& F:Frames)
        Csv.Appendf(TEXT("%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n"),F.Wall,F.Game,F.Render,F.GPU,F.Vehicle,F.Telemetry);
    FString Json;
    if(!FJsonSerializer::Serialize(Info.ToSharedRef(),TJsonWriterFactory<>::Create(&Json)) ||
        !FFileHelper::SaveStringToFile(Csv,*(Dir/TEXT("frames.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !FFileHelper::SaveStringToFile(Json,*(Dir/TEXT("performance.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        UE_LOG(LogTemp,Error,TEXT("Performance Lab could not save capture"));
}

bool ACarLabGameMode::TickPerformance(ACarPawn* C)
{
    Performance->Sample(*C);
    const int32 Frame=Performance->Tick-1;
    auto Finish=[&](bool Pass){
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Pass);
        return true;
    };
    if(TestName==TEXT("perf_garage")){
        // Quick menus pause world time, so advance by rendered ticks.
        using Page=ACarPawn::EQuickPage;
        switch(Frame){
        case 0:
            SetTickableWhenPaused(true);
            WorkflowReference=MakeShared<FJsonObject>();
            C->OpenGarage();
            break;
        case 120: C->OpenTracks(); break;
        case 180:
            if(C->QuickPage!=Page::Tracks)return Finish(false);
            C->OpenSetups();
            break;
        case 240:
            if(C->QuickPage!=Page::Setups)return Finish(false);
            C->CloseQuickMenu();
            C->ApplyPreset(2);
            WorkflowReference->SetStringField(TEXT("preset"),C->SetupTitle);
            break;
        case 300: C->RestoreBaseline(); break;
        case 360:
            return Finish(C->bSetupOpen && C->QuickPage==Page::Closed && C->SetupTitle.IsEmpty()
                && !WorkflowReference->GetStringField(TEXT("preset")).IsEmpty());
        }
        return true;
    }
    if(TestName==TEXT("hill_climb") && Frame==0){
        // Join the existing acceptance driver after its menu and gearbox tests.
        WorkflowReference=MakeShared<FJsonObject>();
        C->OpenGarage();
        C->DriveHillClimb();
        if(!C->HillCourse)return Finish(false);
        WorkflowStage=2;
        Elapsed=0;
        return true;
    }
    if(Frame>0 && (TestName==TEXT("hill_climb") || TestName==TEXT("rally_stage"))){
        const bool Stage=TestName==TEXT("rally_stage");
        if(!C->HillCourse || (Stage && !C->HillRouteKey.Contains(TEXT("morton-cutoff"))))return Finish(false);
        if(Performance->TargetM>0 && C->Hill.DistanceM>=Performance->TargetM){
            WorkflowReference->SetNumberField(TEXT("distance_m"),C->Hill.DistanceM);
            return Finish(C->Hill.Started && !C->Hill.Recoveries && (!Stage || AITestMaxError<2.5f));
        }
    }
    return false;
}
