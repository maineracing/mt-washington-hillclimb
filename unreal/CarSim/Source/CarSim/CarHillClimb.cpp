#include "CarHillClimb.h"
#include "CornerRoad.h"
#include "Misc/CommandLine.h"
#include "CarLab.h"
#include "CarVenues.h"
#include "CarRallyStage.h"
#include "CarDrivingAudio.h"
#include "CarMovement.h"
#include "Camera/CameraTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "Algo/BinarySearch.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/Level.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

namespace
{
// Restrict directional shadow pages to the driving corridor. The summer
// stage has no volumetric fog requiring coarse pages across the whole range.
constexpr auto HillShadowPriority=ECVF_SetByPluginLowPriority;
const FName HillShadowTag(TEXT("CarSimHill"));

bool EnableHillShadows()
{
    auto& Console=IConsoleManager::Get();
    auto* Enable=Console.FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable"));
    if (!FApp::CanEverRender() || !Enable || Enable->GetInt()!=0 ||
        (Enable->GetFlags() & ECVF_SetByMask)>=HillShadowPriority) return false;

    Enable->Set(1,HillShadowPriority,HillShadowTag);
    auto Set=[&](const TCHAR* Name,int32 Value) {
        if (auto* Var=Console.FindConsoleVariable(Name); Var && (Var->GetFlags() & ECVF_SetByMask)<HillShadowPriority)
            Var->Set(Value,HillShadowPriority,HillShadowTag);
    };
    Set(TEXT("r.Shadow.Virtual.Clipmap.FirstLevel"),10);
    Set(TEXT("r.Shadow.Virtual.Clipmap.LastLevel"),16);
    Set(TEXT("r.Shadow.Virtual.MarkCoarsePagesDirectional"),0);
    return true;
}
}

// Route projection divides by each segment's squared length. Validate a streamed
// course before timing, recovery or the HUD can reference its road and splits.
static bool ValidHillGeometry(const ACarHillCourse& Course)
{
    if (Course.Road.Num()<2 || !FMath::IsFinite(Course.DistanceM) || Course.DistanceM<=0 ||
        Course.SplitStations.IsEmpty() || Course.SplitStations.Num()!=Course.SplitNames.Num()) return false;
    for (int32 I=0; I<Course.Road.Num(); ++I) {
        if (Course.Road[I].ContainsNaN() || (I && Course.Road[I].Equals(Course.Road[I-1]))) return false;
    }
    double Previous=0;
    for (double Station : Course.SplitStations) {
        if (!(Previous<Station && Station<Course.DistanceM)) return false;
        Previous=Station;
    }
    return true;
}

static FString HillRecordPath(bool Race, const FString& Key, ERoadCar Car)
{
    if (Race && Car!=ERoadCar::Midnight)
        return FPaths::ProjectSavedDir()/TEXT("HillClimb")/Key/(FString(RoadCars::Key(Car))+TEXT(".best"));
    if(CornerRoad::Known(Key) && CornerRoad::Enabled())
        return FPaths::ProjectSavedDir()/TEXT("HillClimb")/Key/(FParse::Param(FCommandLine::Get(),TEXT("GravelRide"))?(FParse::Param(FCommandLine::Get(),TEXT("RallyBalance"))?TEXT("RallyBalance1"):TEXT("GravelRide1")):TEXT("CornerMix1"))/(Race?TEXT("Midnight2026.best"):TEXT("Lab.best"));
    if (Key!=FCarVenueRegistry::Get().Base(ECarRouteSource::Hill).Key)
        return FPaths::ProjectSavedDir()/TEXT("HillClimb")/Key/(Race ? TEXT("Midnight2026.best") : TEXT("Lab.best"));
    return FPaths::ProjectSavedDir()/(Race ? TEXT("HillClimb/Midnight2026.best") : TEXT("HillClimb/MountWashington.best"));
}

double ACarHillCourse::EdgeCmAt(double StationM) const
{
    if (!IsRallyStage()) return 305.;
    const double Index=FMath::Clamp(StationM/DistanceM,0.,1.)*(StageHalfWidthCm.Num()-1);
    const int32 I=FMath::Min(FMath::FloorToInt(Index),StageHalfWidthCm.Num()-2);
    return FMath::Lerp(double(StageHalfWidthCm[I]),double(StageHalfWidthCm[I+1]),Index-I);
}

FVector ACarHillCourse::At(double StationM) const
{
    const double Index = FMath::Clamp(StationM / DistanceM, 0., 1.) * (Road.Num()-1);
    const int32 I = FMath::Min(FMath::FloorToInt(Index), Road.Num()-2);
    return FMath::Lerp(Road[I], Road[I+1], Index-I);
}

ACarHillCourse::ACarHillCourse()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Course origin")));
    RootComponent->SetMobility(EComponentMobility::Static);
    // Keep the cloud deck above the summit and stream it out with the course.
    auto* Clouds=CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Mountain clouds"));
    Clouds->SetupAttachment(RootComponent);
    Clouds->SetLayerBottomAltitude(2.65f);
    Clouds->SetLayerHeight(3.2f);
    Clouds->SetViewSampleCountScale(.75f);
    Clouds->SetShadowViewSampleCountScale(.5f);
    Clouds->SetTracingMaxDistance(45.f);
    for (const TCHAR* Species : {TEXT("Red spruce"), TEXT("Balsam fir"), TEXT("Paper birch"), TEXT("Sugar maple")}) {
        auto* Trees = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Species);
        Trees->SetupAttachment(RootComponent);
        Trees->SetMobility(EComponentMobility::Static);
        Trees->SetCollisionProfileName(TEXT("NoCollision"));
        Trees->SetCullDistances(65000, 135000);
        Forest.Add(Trees);
    }
    struct FVergeMesh { const TCHAR* Name; int32 CullCm; };
    for (const FVergeMesh& Group : {FVergeMesh{TEXT("WoodlandGrass"), 8500}, {TEXT("AlpineSedge"), 8500},
        {TEXT("Granite"), 22000}, {TEXT("GravelChips"), 5500}, {TEXT("EdgePost"), 38000}}) {
        auto* Instances = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(Group.Name);
        Instances->SetupAttachment(RootComponent);
        Instances->SetMobility(EComponentMobility::Static);
        Instances->SetCollisionProfileName(TEXT("NoCollision"));
        Instances->SetGenerateOverlapEvents(false);
        Instances->SetCanEverAffectNavigation(false);
        Instances->SetCastShadow(false);
        Instances->SetCullDistances(0, Group.CullCm);
        Instances->ComponentTags.Add(TEXT("HillRoadside"));
        Roadside.Add(Instances);
    }
}

FTransform ACarHillCourse::Grid(int32 Index, double OffsetCm) const
{
    const FVector Forward = (Road[Index+1] - Road[Index]).GetSafeNormal();
    const FVector Local = Road[Index] + OffsetCm*Forward + FVector(0,0,15);
    return FTransform(Forward.Rotation(), GetActorTransform().TransformPosition(Local));
}

FString FHillPaceNote::Label() const
{
    const TCHAR* Severity = TEXT("Easy");
    switch (Bend) {
    case EHillBend::Medium: Severity = TEXT("Medium"); break;
    case EHillBend::Tight: Severity = TEXT("Tight"); break;
    case EHillBend::Hairpin: Severity = TEXT("Hairpin"); break;
    case EHillBend::Easy: break;
    }
    return FString(Severity) + (Right ? TEXT(" right") : TEXT(" left"));
}

void ACarHillCourse::BuildPaceNotes()
{
    PaceNotes.Reset();
    if (Road.Num() < 3 || DistanceM <= 0.) return;
    const int32 Last = Road.Num()-1;
    const double StepM = DistanceM/Last;
    const int32 Window = FMath::Max(1, FMath::RoundToInt(8./StepM));
    TArray<double> Curvature; // Signed radians per metre, positive toward Unreal's local right.
    Curvature.Init(0., Road.Num());
    for (int32 I=1; I<Last; ++I) {
        const int32 A = FMath::Max(0, I-Window), B = FMath::Min(Last, I+Window);
        const FVector2D In(Road[I]-Road[A]), Out(Road[B]-Road[I]);
        const double Angle = FMath::Atan2(FVector2D::CrossProduct(In,Out), FVector2D::DotProduct(In,Out));
        Curvature[I] = Angle / (.5*(B-A)*StepM);
    }

    int32 First = INDEX_NONE, LastBent = INDEX_NONE;
    auto AddBend = [&]() {
        if (First == INDEX_NONE) return;
        double NetAngle = 0., Peak = 0.;
        for (int32 I=First; I<=LastBent; ++I) {
            NetAngle += Curvature[I]*StepM;
            Peak = FMath::Max(Peak, FMath::Abs(Curvature[I]));
        }
        const double Degrees = FMath::Abs(FMath::RadiansToDegrees(NetAngle));
        if (Degrees < 10.) return; // Ignore small corrections, retain short opposing bends.
        const double RadiusM = 1./Peak;
        EHillBend Bend = EHillBend::Easy;
        if (Degrees >= 120. && RadiusM <= 35.) Bend = EHillBend::Hairpin;
        else if (RadiusM < 35.) Bend = EHillBend::Tight;
        else if (RadiusM < 75.) Bend = EHillBend::Medium;
        // A moderate 4.2 m/s² lateral acceleration gives a stage advisory in 5 km/h steps.
        const int32 Guide = FMath::Clamp(5*FMath::RoundToInt(3.6*FMath::Sqrt(4.2*RadiusM)/5.), 20, 85);
        PaceNotes.Add(FHillPaceNote{(First-.5)*StepM, (LastBent+.5)*StepM, NetAngle>0., Bend, Guide});
    };
    for (int32 I=1; I<Last; ++I) {
        if (FMath::Abs(Curvature[I]) < 1./350.) continue;
        if (First == INDEX_NONE || Curvature[I]*Curvature[LastBent] < 0. || (I-LastBent-1)*StepM > 12.) {
            AddBend();
            First = I;
        }
        LastBent = I;
    }
    AddBend();
}

int32 ACarHillCourse::PaceNoteAt(double StationM) const
{
    return Algo::LowerBoundBy(PaceNotes, StationM, &FHillPaceNote::ExitM);
}

void ACarPawn::LeaveHillClimb()
{
    for (auto Actor : HiddenFacilityScenery)
        if (Actor.IsValid()) Actor->SetActorHiddenInGame(false);
    HiddenFacilityScenery.Reset();
    if (bHillShadows) {
        IConsoleManager::Get().UnsetAllConsoleVariablesWithTag(HillShadowTag,HillShadowPriority);
        bHillShadows=false;
    }
    if (HillCourse && HillCourse->IsRallyStage()) HillCourse->Destroy();
    HillCourse = nullptr;
    HillRouteKey.Reset();
    Hill = {};
    if (HillLevel) {
        HillLevel->SetShouldBeVisible(false);
        HillLevel->SetShouldBeLoaded(false);
        HillLevel->SetIsRequestingUnloadAndRemoval(true);
        HillLevel = nullptr;
    }
}

void ACarPawn::DriveHillClimb()
{
    const auto& Registry=FCarVenueRegistry::Get();
    const int32 Active=Registry.IndexOf(HillRouteKey);
    DriveHillRoute(Active==INDEX_NONE ? Registry.Base(ECarRouteSource::Hill) : Registry.Routes()[Active]);
}

void ACarPawn::DriveHillRoute(const FCarRoute& Route)
{
    const bool RallyStage=Route.Source==ECarRouteSource::RallyStage;
    if (!RallyStage && Route.Map.IsEmpty()) { GarageMessage=TEXT("Hill route unavailable. Check Data/venues.json."); return; }
    if (Study.Active() || Tour.Active || SpringComparison.Active) return;
    CancelBench();
    if (HillCourse && HillRouteKey!=Route.Key) LeaveHillClimb();
    const bool LoadRecord=!HillCourse || CastChecked<UCarMovement>(Movement())->bMidnight2026!=bRaceHill ||
        CastChecked<UCarMovement>(Movement())->Handling.Model!=RoadCar;
    if (!HillCourse) {
        bool Found = false;
        if (RallyStage) HillCourse=CarRallyStage::Spawn(GetWorld(),Route);
        else HillLevel = ULevelStreamingDynamic::LoadLevelInstance(this,
            Route.Map, FVector(0,3000000,0), FRotator::ZeroRotator, Found);
        if (Found && HillLevel) {
            GetWorld()->FlushLevelStreaming(EFlushLevelStreamingType::Full);
            if (ULevel* Level = HillLevel->GetLoadedLevel()) {
                for (AActor* Actor : Level->Actors) {
                    if (auto* Stage = Cast<ACarHillCourse>(Actor)) { HillCourse = Stage; break; }
                }
            }
        }
        if (!HillCourse || !ValidHillGeometry(*HillCourse)) {
            LeaveHillClimb();
            OpenGarage();
            GarageMessage = Route.Name+(RallyStage ? TEXT(" could not load. Check the stage pack.") : TEXT(" could not load. Rebuild the hill-climb map."));
            return;
        }
        HillRouteKey=Route.Key;
        CarSharedAssets::Place(HillCourse,Route.Objects,HillCourse->DistanceM,[&](double Station,double Offset) {
            const FVector Forward=HillCourse->At(Station+1)-HillCourse->At(Station-1);
            const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
            return FTransform(Forward.Rotation(),HillCourse->At(Station)+Right*(Offset*100.));
        });
        HillCourse->PrepareEdgePosts();
        if (!RallyStage) HillCourse->BuildPaceNotes();
        // A tagged layer restores the facility value on unload and yields to
        // device profiles, user overrides and explicit command-line settings.
        bHillShadows=EnableHillShadows();
        // The lab's photographic sky sphere and valley floor are visible from
        // the distant course. Let the shared SkyAtmosphere render its own sky.
        TArray<AActor*> Scenery;
        UGameplayStatics::GetAllActorsWithTag(this,TEXT("VehicleLabScenery"),Scenery);
        for (AActor* Actor : Scenery) {
            if (!Actor->IsHidden()) {
                Actor->SetActorHiddenInGame(true);
                HiddenFacilityScenery.Add(Actor);
            }
        }
    }
    if (LoadRecord) {
        HillBest={};
        if (!bTestMode) HillBest.Load(*HillCourse,HillRecordPath(bRaceHill,HillRouteKey,RoadCar));
    }
    bHistoryOpen = bTraceOpen = bSetupOpen = bOnCircuit = bControllerMenuOpen = bDirtPad = false;
    CircuitDriver = ECarCircuitDriver::Human;
    StartTransform = HillCourse->Grid(0, HillGridOffsetCm());
    ResetCar();
    Movement()->SetHandbrakeInput(false);
    EnableMenuInput();
    ApplyCameraView();
}

void ACarPawn::DriveHillClimbInView(ECarDriveView View)
{
    DriveHillClimb();
    if (HillCourse) {
        DriveView = View;
        ApplyCameraView();
    }
}

void ACarPawn::HillPracticeOrGhost()
{
    if (!HillCourse) { ToggleLapGhost(); return; }
    if (!IsHumanDriving()) return;
    // Never interrupt a live full-stage attempt with a stick click.
    if (!Hill.Practicing() && !Hill.HoldingGrid) return;
    const int32 Gate=Hill.HoldingGrid ? Hill.PracticeGate+1 : Hill.PracticeGate;
    if (HillCourse->SplitStations.IsValidIndex(Gate)) StagePractice(Gate);
    else ResetCar();
}

void ACarPawn::StagePractice(int32 Gate)
{
    if (!HillCourse || !HillCourse->SplitStations.IsValidIndex(Gate) ||
        !HillCourse->SplitNames.IsValidIndex(Gate)) return;
    const double S=HillCourse->SplitStations[Gate];
    const int32 I=FMath::Clamp(FMath::FloorToInt((S-6.)*(HillCourse->Road.Num()-1)/HillCourse->DistanceM),
        0,HillCourse->Road.Num()-2);
    const FTransform FullGrid=StartTransform;
    StartTransform=HillCourse->Grid(I);
    ResetCar();
    StartTransform=FullGrid;
    Hill.PracticeGate=Gate;
    Hill.Segment=I;
    Hill.DistanceM=I*HillCourse->DistanceM/(HillCourse->Road.Num()-1);
}

void ACarPawn::RecoverHillClimb()
{
    if (OnRally()) { RecoverRally(); return; }
    if (!HillCourse || Hill.Finished || bControllerMenuOpen || Hill.HoldingRejoin) return;
    if (!Hill.Started) {
        if (Hill.Practicing()) StagePractice(Hill.PracticeGate);
        else ResetCar();
        return;
    }
    FHillRun Run = Hill;
    const FTransform Restart = StartTransform;
    if (Run.RejoinM.IsSet()) {
        // Keep the fractional position between route samples and face up the grade.
        Run.DistanceM=Run.RejoinM.GetValue();
        const auto& Road=HillCourse->Road;
        Run.Segment=FMath::Min(Road.Num()-2,FMath::FloorToInt(Run.DistanceM*(Road.Num()-1)/HillCourse->DistanceM));
        const double Offset=FVector::Distance(Road[Run.Segment],HillCourse->At(Run.DistanceM));
        StartTransform=HillCourse->Grid(Run.Segment,Offset);
        Run.RejoinM.Reset();
        Run.HoldingRejoin=true;
    } else {
        StartTransform=HillCourse->Grid(Run.Segment);
    }
    ResetAtStartTransform(); // A recovery continues this run, including its broken posts.
    StartTransform = Restart;
    Hill = Run;
    Hill.HasPrevious = false;
    Hill.OffRoad = false;
    Hill.OffRoadTravelCm = 0.;
    if (Hill.HoldingRejoin) Movement()->SetBrakeInput(1.f);
    Hill.Time += 5;
    ++Hill.Recoveries;
}

void ACarPawn::UpdateHillClimb(float Delta)
{
    if (!HillCourse) return;
    const FVector Velocity=GetVelocity();
    if (Velocity.SizeSquared2D()>1.) {
        const FVector Travel=Hill.HasPrevious && !Hill.Finished ?
            GetActorLocation()-HillCourse->GetActorTransform().TransformPosition(Hill.PreviousPosition) : FVector::ZeroVector;
        if (HillCourse->StrikeEdgePosts(GetActorTransform(),Travel,Velocity) && DrivingAudio)
            DrivingAudio->ChassisImpact(FMath::Clamp(float(Velocity.Size2D())*.10f,120.f,310.f));
    }
    if (Hill.Finished) return;
    if (DriveView==ECarDriveView::Chase) {
        // Orbit the pivot up the grade so the car stays clear of the bottom
        // of the frame. Tilting just the lens crops the rear on steep climbs.
        const FVector RoadAhead=HillCourse->At(Hill.DistanceM+18.)-HillCourse->At(Hill.DistanceM);
        const float Pitch=Hill.OffRoad ? 0.f : FMath::Clamp(float(RoadAhead.Rotation().Pitch)*.56f,-3.f,8.f);
        HillLookPitch=FMath::FInterpTo(HillLookPitch,Pitch,Delta,4.f);
        CameraBoom->SetRelativeRotation(FRotator(-13.+HillLookPitch,0,0));
    }
    if (Hill.HoldingGrid || Hill.HoldingRejoin) {
        if (Throttle>=.04f) Hill.HoldingGrid=Hill.HoldingRejoin=false;
        Movement()->SetBrakeInput(Hill.HoldingGrid || Hill.HoldingRejoin ? 1.f : Brake);
    }
    Hill.UpdatePosition(*HillCourse, HillCourse->GetActorTransform().InverseTransformPosition(GetActorLocation()), Delta);
    if (IsRaceHill()) {
        const auto& Reading=CastChecked<UCarMovement>(Movement())->PowerReading;
        const FVector Road=HillCourse->At(Hill.DistanceM+2.)-HillCourse->At(Hill.DistanceM-2.);
        const FVector Forward=HillCourse->GetActorTransform().InverseTransformVectorNoScale(GetActorForwardVector());
        if (Reading) Reading->HillAlignment.Store(FVector::DotProduct(Forward.GetSafeNormal2D(),Road.GetSafeNormal2D()));
    }
    if (Hill.Finished && !Hill.Practicing()) {
        FHillRecord Attempt{Hill.Splits};
        Attempt.Times.Add(Hill.Time);
        if (Attempt.Valid(*HillCourse) && (HillBest.Times.IsEmpty() || Hill.Time<HillBest.Times.Last())) {
            Hill.NewBest=true;
            HillBest=MoveTemp(Attempt);
            Hill.SaveFailed=!bTestMode && !HillBest.Save(*HillCourse,HillRecordPath(bRaceHill,HillRouteKey,RoadCar));
        }
    }
}

void FHillRun::UpdatePosition(const ACarHillCourse& Course, const FVector& P, double Delta)
{
    if (Finished) return;
    if (Started) Time += Delta;
    const TArray<FVector>& Road = Course.Road;
    const double TravelCm = HasPrevious ? FVector::Distance(P, PreviousPosition) : 0.;
    // A stationary excursion used to rescan up to the entire route each tick.
    if (OffRoad && HasPrevious && TravelCm<.01) return;
    const double StepCm = Course.DistanceM*100./(Road.Num()-1);
    const int32 Reach = FMath::Clamp(FMath::CeilToInt(TravelCm/StepCm)+2, 3, 20);
    double Closest = TNumericLimits<double>::Max(), Along = 0.;
    int32 Best = Segment;
    auto Search = [&](int32 Radius) {
        for (int32 I=FMath::Max(0,Segment-Radius); I<=FMath::Min(Road.Num()-2,Segment+Radius); ++I) {
            const FVector Edge = Road[I+1]-Road[I];
            const double T = FVector::DotProduct(P-Road[I], Edge)/Edge.SizeSquared();
            const double D = FVector::DistSquared(P, Road[I]+FMath::Clamp(T,0.,1.)*Edge);
            if (D < Closest) { Closest=D; Best=I; Along=T; }
        }
    };
    constexpr double CorridorCm = 650.;
    Search(Reach);
    if (Closest > FMath::Square(CorridorCm) && OffRoad) {
        // Try the original leg first at a switchback. On re-entry, search the
        // stretch the car could have covered since leaving that leg.
        const int32 RejoinReach = Reach + FMath::CeilToInt(1.5*OffRoadTravelCm/StepCm);
        Search(FMath::Min(RejoinReach, Road.Num()));
    }
    // Interpolate the crossing within the tick. A fast frame can end well beyond
    // the paint, so judge the car at the plane rather than at the frame endpoint.
    auto Crossing = [&](const FVector& Line, const FVector& Direction, double GateM, double& Fraction) {
        const FVector Forward=Direction.GetSafeNormal2D();
        const double Before=FVector::DotProduct(PreviousPosition-Line,Forward);
        const double After=FVector::DotProduct(P-Line,Forward);
        if (!HasPrevious || Before>=0 || After<0) return false;
        Fraction=-Before/(After-Before);
        const FVector Across=FMath::Lerp(PreviousPosition,P,Fraction)-Line;
        return Across.SizeSquared2D()<=FMath::Square(Course.EdgeCmAt(GateM)+10.) && FMath::Abs(Across.Z)<170.;
    };
    double Fraction=0;
    const double Station = (Best+FMath::Clamp(Along,0.,1.))*StepCm*.01;
    auto GateCrossing = [&](double Gate) {
        return FMath::Abs(Station-Gate)<=Reach*StepCm*.01 &&
            Crossing(Course.At(Gate),Course.At(Gate+2.)-Course.At(Gate-2.),Gate,Fraction);
    };
    const double StartM=Practicing()?Course.SplitStations[PracticeGate]:0.;
    if (!Started && !HoldingGrid && GateCrossing(StartM)) {
        Started=true;
        Time=(1.-Fraction)*Delta;
    }
    if (Started) {
        // Use the local half width, with a little margin on return to avoid chatter.
        const double EdgeCm=Course.EdgeCmAt(Station);
        const double Across=FVector::Dist2D(P,Course.At(Station));
        if (!RejoinM.IsSet() && (Across>EdgeCm || Closest>FMath::Square(CorridorCm))) {
            const double PreviousAcross=FVector::Dist2D(PreviousPosition,Course.At(DistanceM));
            const double T=HasPrevious && Across>EdgeCm && PreviousAcross<EdgeCm
                ? (EdgeCm-PreviousAcross)/(Across-PreviousAcross) : 0.;
            RejoinM=FMath::Lerp(DistanceM,Station,T);
        } else if (RejoinM.IsSet() && Across<EdgeCm-20. && Closest<FMath::Square(EdgeCm)) {
            RejoinM.Reset();
        }
    }
    const int32 Last=Road.Num()-1;
    // Count each uphill gate once. A bypass keeps the clock running but
    // leaves a gap in the scorecard and cannot displace a complete best run.
    if (Started && !Practicing() && Splits.Num()<Course.SplitStations.Num()) {
        const double Gate = Course.SplitStations[Splits.Num()];
        if (GateCrossing(Gate)) {
            Splits.Add(Time-(1.-Fraction)*Delta);
        } else if (!RejoinM.IsSet() && Closest<=FMath::Square(CorridorCm) && Station>Gate+12.) {
            Splits.Add(0.);
        }
    }
    const double FinishM=Practicing() && Course.SplitStations.IsValidIndex(PracticeGate+1)
        ? Course.SplitStations[PracticeGate+1] : Course.DistanceM;
    if (Started && GateCrossing(FinishM)) {
        Finished=true;
        RejoinM.Reset();
        OffRoad=false;
        Segment=FMath::Min(Last-1,FMath::FloorToInt(FinishM*100./StepCm));
        Time-=(1.-Fraction)*Delta;
        DistanceM=FinishM;
        return;
    }
    PreviousPosition=P;
    HasPrevious=true;
    OffRoad = Closest > FMath::Square(CorridorCm);
    if (OffRoad) {
        OffRoadTravelCm = FMath::Min(OffRoadTravelCm + TravelCm, Course.DistanceM*100.);
        return;
    }
    OffRoadTravelCm = 0.;
    Segment = Best;
    DistanceM = Station;
}

void ACarPawn::ApplyHillCamera(float Delta, FMinimalViewInfo& View)
{
    // Restrict the grade to this view. The garage and test pad share the same sun.
    auto& Settings=View.PostProcessSettings;
    View.PostProcessBlendWeight=1.f;
    Settings.bOverride_ColorContrast=true;
    Settings.ColorContrast=FVector4(1.08,1.08,1.08,1.);
    Settings.bOverride_ColorGainShadows=true;
    Settings.ColorGainShadows=FVector4(.89,.97,1.07,1.);
    Settings.bOverride_VignetteIntensity=true;
    Settings.VignetteIntensity=.32f;
    Settings.bOverride_AmbientOcclusionIntensity=true;
    Settings.AmbientOcclusionIntensity=.85f;
    if (DriveView==ECarDriveView::Overhead) return;

    // Ease the view toward the bend, with the strongest effect in chase.
    // Don't lead the driver into the next leg while reversing or recovering.
    const bool Chase=DriveView==ECarDriveView::Chase;
    const FVector Here=HillCourse->At(Hill.DistanceM);
    const auto Transform=HillCourse->GetActorTransform();
    const FVector Heading=Transform.TransformVectorNoScale(HillCourse->At(Hill.DistanceM+5.)-Here);
    const double Speed=FVector::DotProduct(GetVelocity(),Heading.GetSafeNormal())*.01;
    const float Weight=FMath::Clamp(float(Speed-2.)/8.f,0.f,1.f);
    const FVector Ahead=Transform.TransformVectorNoScale(HillCourse->At(Hill.DistanceM+FMath::Clamp(Speed*1.4,12.,32.))-Here);
    const bool Aligned=!Hill.OffRoad && !Hill.Finished &&
        FVector::DotProduct(Heading.GetSafeNormal2D(),GetActorForwardVector())>.65;
    const float Turn=FMath::FindDeltaAngleDegrees(Heading.Rotation().Yaw,Ahead.Rotation().Yaw);
    const float Lead=Aligned ? Weight*FMath::Clamp(.34f*Turn,-9.f,9.f) : 0.f;
    HillLookYaw=FMath::FInterpTo(HillLookYaw,Lead,Delta,5.f);
    HillSpeedFov=FMath::FInterpTo(HillSpeedFov,FMath::Clamp(float(Speed-12.)*.25f,0.f,6.f),Delta,3.f);
    View.Rotation.Yaw+=HillLookYaw*(Chase ? 1.f : .45f);
    if (Chase) {
        View.FOV+=HillSpeedFov;
    }
}
