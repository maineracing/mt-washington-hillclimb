#pragma once

#include "CoreMinimal.h"
#include "MiniRallyPrints.h"
#include "MiniRallyGrid.h"

class ACarPawn;
class USplineComponent;
class UMaterialInterface;
class UProceduralMeshComponent;

// Only the Mini Rally actor owns road geometry. Retiring vehicle simulations
// may still read the published grip grid, never UObjects or pending imprints.
struct FMiniRallyRoad
{
    struct FContact
    {
        float Grip=1.f;
        float WearMm=0.f;
        float RutMm=0.f; // original groove depth before wear, negative on a lip
    };
    bool Build(USplineComponent& Path,UMaterialInterface* Gravel,UMaterialInterface* Dirt,
        int SoilStartPct,int SoilEndPct,double (*Terrain)(double,double));
    void Drive(const ACarPawn& Car);
    void Restore();
    void SetWear(bool Enabled);
    float GravelAt(const FVector& WorldCm) const;
    FContact Contact(const FVector& WorldCm) const;
    float PrintAt(const FVector& WorldCm) const;

private:
    // 20 cm cross-track cells across the driving surface, wider on the verge.
    static constexpr int Width=49,Middle=Width/2;
    struct FCell
    {
        float Z=0,Shade=1,Grip=1;
        float Cut=0,Heap=0,RutMm=0;
    };
    struct FRow
    {
        FVector2D Center,Right;
        float Soft=0,Fade=0;
        double Groove[2]={};
        FCell Cells[Width];
    };
    struct FPiece
    {
        int Start,End;
        bool Soil,Dirty=false,Worn=false,PendingPrints=false;
        TWeakObjectPtr<UProceduralMeshComponent> Mesh,Tracks,Stones;
    };
    struct FTrack
    {
        int Row=INDEX_NONE;
        double Offset=0;
    };
    static double Across(int Col);
    static double RoadColumn(double Y);
    static void ScatterChips(struct FRallyMesh& Stones,const struct FProcMeshSection& Road,
        int First,int Row,const FMiniRallyPrints& Loose,bool Soil,bool Wear);
    FTrack Locate(const FVector& WorldCm) const;
    void Publish(FPiece& Piece,USplineComponent* Path=nullptr,UMaterialInterface* Material=nullptr);
    void DrawTracks(FPiece& Piece,USplineComponent* Path);
    void Print(int Row,double From,double To,double TireWidth,float Load,float Slide);
    void Stamp(int Row,double Offset,float Work);

    FVector Origin;
    TArray<FRow> Rows;
    MiniRallyGrid::FIndex Lookup;
    TArray<FMiniRallyPrints> Prints;
    TArray<FPiece> Pieces;
    TArray<FContact> Published;
    mutable FRWLock GripLock;
    FTrack Last[4];
    bool WearEnabled=true;
    TWeakObjectPtr<UMaterialInterface> GroundMaterial;
    int Revision=INDEX_NONE;
};
