#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CarHillClimb.generated.h"

enum class EHillBend { Easy, Medium, Tight, Hairpin };

struct FHillPaceNote
{
    double EntryM, ExitM;
    bool Right;
    EHillBend Bend;
    int32 GuideKmh;
    FString Label() const;
    FString RallyCall;
};

// Local centimetres at uniform horizontal station intervals, baked from the crowned pavement.
UCLASS()
class CARSIM_API ACarHillCourse : public AActor
{
    GENERATED_BODY()
public:
    ACarHillCourse();
    UPROPERTY(EditAnywhere) TArray<FVector> Road;
    UPROPERTY(EditAnywhere) double DistanceM = 0;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> Forest;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> Roadside;
    UPROPERTY(EditInstanceOnly) TArray<double> SplitStations;
    UPROPERTY(EditInstanceOnly) TArray<FString> SplitNames;
    // Runtime-only gravel stage data. Baked hills retain their original widths.
    TArray<float> StageHalfWidthCm;
    double MinElevationCm=0, MaxElevationCm=0;
    bool IsRallyStage() const { return !StageHalfWidthCm.IsEmpty(); }
    double EdgeCmAt(double StationM) const;
    FVector At(double StationM) const;
    FTransform Grid(int32 Index, double OffsetCm = 0) const;
    TArray<FHillPaceNote> PaceNotes;
    void BuildPaceNotes();
    int32 PaceNoteAt(double StationM) const;

    void PrepareEdgePosts();
    void RestoreEdgePosts();
    bool StrikeEdgePosts(const FTransform& Car, const FVector& Travel, const FVector& Velocity);
    int32 BrokenPostCount() const { return BrokenPosts.Num(); }
private:
    UPROPERTY(Transient) TObjectPtr<UHierarchicalInstancedStaticMeshComponent> EdgePosts;
    struct FBrokenPost {
        FTransform Original;
        TWeakObjectPtr<AActor> Debris;
    };
    TMap<int32,FBrokenPost> BrokenPosts;
};

struct FHillRun
{
    void UpdatePosition(const ACarHillCourse& Course, const FVector& LocalPosition, double Delta);
    TArray<double> Splits;
    int32 PracticeGate = INDEX_NONE;
    bool Practicing() const { return PracticeGate!=INDEX_NONE; }
    int32 Recoveries = 0;
    bool NewBest = false;
    bool SaveFailed = false;
    int32 Segment = 0;
    double DistanceM = 0;
    double Time = 0;
    FVector PreviousPosition = FVector::ZeroVector;
    bool HasPrevious = false;
    bool OffRoad = false;
    double OffRoadTravelCm = 0.;
    // The pace notes can keep tracking across gravel. Recovery stays at the asphalt edge.
    TOptional<double> RejoinM;
    bool HoldingRejoin = false;
    bool HoldingGrid = true;
    bool Started = false;
    bool Finished = false;
};

// Cumulative gate times from one complete ascent, including the finish.
struct FHillRecord
{
    TArray<double> Times;
    bool Valid(const ACarHillCourse& Course) const;
    bool Save(const ACarHillCourse& Course, const FString& Path) const;
    bool Load(const ACarHillCourse& Course, const FString& Path);
};
