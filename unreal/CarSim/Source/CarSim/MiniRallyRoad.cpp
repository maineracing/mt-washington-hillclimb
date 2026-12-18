#include "MiniRallyRoad.h"
#include "CornerRoad.h"
#include "CarLab.h"
#include "CarTireEffects.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "CarRallyMesh.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SplineComponent.h"
#include "Misc/ScopeRWLock.h"

namespace
{
// Packed linear data for M_RallyRoad. Physical grip and wear stay in the
// collision samples, independently of this material and visible gravel.
FColor RoadFields(float Track,float Aggregate,float Soil,float Shade)
{
    return FLinearColor(Track,Aggregate*.25f,Soil,Shade*.79f).ToFColor(false);
}
}

double FMiniRallyRoad::Across(int Col)
{
    const int I=Col-Middle;
    return FMath::Sign(I)*(FMath::Abs(I)==24 ? 6.6 : FMath::Abs(I)==23 ? 5.4 : .20*FMath::Abs(I));
}

bool FMiniRallyRoad::Build(USplineComponent& Path,UMaterialInterface* Gravel,UMaterialInterface* Dirt,
    int SoilStartPct,int SoilEndPct,double (*Terrain)(double,double))
{
    const double Length=Path.GetSplineLength()*.01;
    const int Steps=MiniRallyGrid::Steps(Length);
    if (!Steps || !Path.IsClosedLoop() || !Gravel || !Dirt || !Terrain ||
        SoilStartPct<=0 || SoilStartPct>=SoilEndPct || SoilEndPct>=100 || !Rows.IsEmpty()) return false;
    Origin=Path.GetComponentLocation();
    GroundMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/MiniRally/M_RallyRoad.M_RallyRoad"),nullptr,LOAD_NoWarn);
    if(!FParse::Param(FCommandLine::Get(),TEXT("OriginalForest"))){
        if(auto* Surface=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Pond/M_LoopTrack.M_LoopTrack"))) GroundMaterial=Surface;
    }
    const int Ends[]={0,Steps*SoilStartPct/100,Steps*SoilEndPct/100,Steps};
    TArray<FRow> CandidateRows;
    CandidateRows.SetNum(Steps+1);
    const auto Local=ESplineCoordinateSpace::Local;
    for(int I=0;I<Steps;++I){
        const double S=Length*I/Steps;
        auto& R=CandidateRows[I];
        R.Center=FVector2D(Path.GetLocationAtDistanceAlongSpline(S*100,Local))*.01;
        const FVector2D Forward=FVector2D(Path.GetDirectionAtDistanceAlongSpline(S*100,Local)).GetSafeNormal();
        if (R.Center.ContainsNaN() || Forward.ContainsNaN() || Forward.IsNearlyZero()) return false;
        R.Right=FVector2D(-Forward.Y,Forward.X);
        R.Fade=FMath::SmoothStep(6.,15.,FMath::Min(S,Length-S));
        R.Soft=FMath::SmoothStep(-5.,5.,Length*FMath::Min(I-Ends[1],Ends[2]-I)/Steps);
        // A worn line bends towards the inside of turns and wanders on straights.
        const auto In=Path.GetDirectionAtDistanceAlongSpline(FMath::Max(0.,S-6.)*100,Local);
        const auto Out=Path.GetDirectionAtDistanceAlongSpline(FMath::Min(Length,S+6.)*100,Local);
        const double Bend=FMath::Clamp(FVector::CrossProduct(In,Out).Z,-.65,.65);
        const double Line=.73*Bend+.18*FMath::Sin(.132*S)+.065*FMath::Sin(.37*S);
        for(int Side:{-1,1})R.Groove[Side>0]=Line+Side*(.82+.035*FMath::Sin(S*.62+Side));
        const double Ripple=FMath::SmoothStep(40.,47.,S)*(1.-FMath::SmoothStep(78.,86.,S));
        const double Broken=FMath::SmoothStep(.32,.95,FMath::Sin(.113*S)*.7+FMath::Cos(.241*S)*.46);
        for(int J=0;J<Width;++J){
            auto& C=R.Cells[J];
            const double Y=Across(J),A=FMath::Abs(Y);
            const auto P=R.Center+R.Right*Y;
            const double Shoulder=FMath::SmoothStep(4.35,6.6,A);
            const double Side=Y<Line?-1.:1.;
            const double Cross=Y-R.Groove[Side>0];
            const double Rut=FMath::Exp(-FMath::Square(Cross/.34));
            const double Lip=FMath::Exp(-FMath::Square((FMath::Abs(Cross)-.48)/.20));
            const double Depth=.014+.015*R.Soft+.014*Broken+.009*(1.+FMath::Sin(.20*S+Side));
            const double Corrugation=(.021*Ripple+.010*Broken)*FMath::Sin(S*2.2+Y*.45);
            const double Grain=FMath::Sin(P.X*1.31+P.Y*.87)*FMath::Sin(P.Y*1.44);
            // Shallow, one-sided washouts. Use the same depressions to darken
            // the material and reduce purchase for the tire actually in them.
            const double Pocket=Broken*FMath::Square(FMath::Max(0.,FMath::Cos(.92*S+Side*1.3)))*
                FMath::Exp(-FMath::Square((Y-Line-Side*1.22)/.64));
            const double Loose=FMath::SmoothStep(1.3,4.5,A);
            const double Relief=Corrugation+(.007+.009*Loose)*Grain+Depth*(.26*Lip-Rut)-.042*Pocket;
            C.RutMm=1000.*(1.-Shoulder)*R.Fade*Depth*(Rut-.26*Lip);
            const double Grade=-.002*A*A-.018*Bend*Y;
            C.Z=Terrain(P.X,P.Y)+FMath::Lerp(R.Fade*(Relief+Grade),-.38,Shoulder);
            if (!FMath::IsFinite(C.Z)) return false;
            C.Shade=1.-.18*Shoulder+R.Fade*(-.44*Rut+.09*Lip-.27*Pocket+.052*Grain);
            C.Grip=1.+R.Fade*(.04*Rut-.07*Lip-.15*Loose-.14*Pocket-.035*Broken);
        }
    }
    Rows=MoveTemp(CandidateRows);
    Prints.SetNum(Steps+1);
    Published.SetNum(Rows.Num()*Width);
    Rows[Steps]=Rows[0];
    Lookup.Build(Rows.Num(),[&](int I){return Rows[I].Center;});
    CornerRoad::Site(true).Reset();
    if(CornerRoad::Enabled()){
        auto Map=MakeShared<CornerRoad::FMap,ESPMode::ThreadSafe>();
        Map->Origin=Origin;
        for(const auto& Row:Rows)Map->Nodes.Add(CornerRoad::FNode{Row.Center,5.6,Row.Soft});
        Map->Finish(Length,true,0);
        CornerRoad::Site(true)=Map;
    }
    // Split exactly at the changes of physical material. Each pair of
    // neighbours uses the same boundary row, including at the timing line.
    for(int K=0;K<3;++K){
        for(int First=Ends[K];First<Ends[K+1];First+=40){
            FPiece& Piece=Pieces.AddDefaulted_GetRef();
            Piece.Start=First;
            Piece.End=FMath::Min(First+40,Ends[K+1]);
            Piece.Soil=K==1;
            Publish(Piece,&Path,Piece.Soil ? Dirt : Gravel);
        }
    }
    return true;
}

void FMiniRallyRoad::Publish(FPiece& Piece,USplineComponent* Path,UMaterialInterface* Material)
{
    FRallyMesh Mesh;
    const FLinearColor Tint=Piece.Soil ? FLinearColor(.54f,.36f,.24f) : FLinearColor(.69f,.72f,.97f);
    TArray<FContact> Samples;
    Samples.Reserve((Piece.End-Piece.Start+1)*Width);
    for(int I=Piece.Start;I<=Piece.End;++I){
        const auto& R=Rows[I];
        for(int J=0;J<Width;++J){
            const auto& C=R.Cells[J];
            const FVector2D P=R.Center+R.Right*Across(J);
            const float Cut=WearEnabled ? C.Cut : 0.f;
            const float Heap=WearEnabled ? C.Heap : 0.f;
            const float Shade=FMath::Clamp(C.Shade-10.f*Cut+8.f*Heap,.24f,1.14f);
            float SoilFraction=R.Soft,SurfaceShade=Shade,StonesOnLine=1.f;
            if(const auto& Profile=CornerRoad::Site(true)){
                const auto Mix=Profile->Row(I,Across(J));
                SoilFraction=Mix.Soil;
                SurfaceShade*=1.f-.83f*Mix.Wet-.65f*Mix.Paved;
                StonesOnLine=1.f-Mix.Paved;
            }
            Mesh.Vertex(FVector(P,C.Z-Cut+Heap),GroundMaterial.IsValid() ?
                RoadFields(0.f,StonesOnLine,SoilFraction,SurfaceShade) : (Tint*Shade).ToFColor(false));
            // Compaction clears gravel. Looser displaced ridges give less bite.
            Samples.Add(FContact{FMath::Clamp(C.Grip+(R.Soft>.5f ? .9f : 2.8f)*Cut-6.f*Heap,.63f,1.10f),
                1000.f*(Cut-Heap),C.RutMm});
        }
        Mesh.Connect(Width);
    }
    if(Path){
        Piece.Mesh=Mesh.Install(Path->GetOwner(),GroundMaterial.IsValid()?GroundMaterial.Get():Material,true,Material->GetPhysicalMaterial());
    }else if(auto* Component=Piece.Mesh.Get()){
        for(auto& N:Mesh.Normals)N.Normalize();
        // Fixed topology lets Chaos refit only the affected triangle mesh.
        Component->UpdateMeshSection(0,Mesh.Positions,Mesh.Normals,Mesh.UV,Mesh.Colors,{});
    }
    DrawTracks(Piece,Path);
    {
        FWriteScopeLock Guard(GripLock);
        FMemory::Memcpy(Published.GetData()+Piece.Start*Width,Samples.GetData(),Samples.Num()*sizeof(FContact));
    }
    Piece.Dirty=false;
}

double FMiniRallyRoad::RoadColumn(double Y)
{
    return Middle+FMath::Clamp(5.*Y,-22.,22.)+FMath::Sign(Y)*FMath::Max(0.,FMath::Abs(Y)-4.4);
}

// Place a fixed number of exposed chips per road cross section. Each
// chip keeps its original rank in the loose layer, so it moves outward
// with the swept material and can be moved again by a different line.
void FMiniRallyRoad::ScatterChips(FRallyMesh& Stones,const FProcMeshSection& Road,int First,int Row,
    const FMiniRallyPrints& Layer,bool Soil,bool Wear)
{
    using Grid=FMiniRallyPrints;
    FRandomStream Random(HashCombine(Row,471));
    const int Count=Soil ? 12 : 34;
    auto Chip=[&](double Y,float Bank,FRandomStream& Rng){
        const double Cross=FMath::Clamp(RoadColumn(Y),0.,double(Width-1));
        const int K=FMath::Min(FMath::FloorToInt(Cross),Width-2);
        const auto* Edge=Road.ProcVertexBuffer.GetData()+(Row-First-1)*Width+K;
        const auto A=FMath::Lerp(Edge[0].Position,Edge[1].Position,Cross-K);
        const auto B=FMath::Lerp(Edge[Width].Position,Edge[Width+1].Position,Cross-K);
        const double T=Rng.FRand();
        const FVector Center=FMath::Lerp(A,B,T)*.01+FVector(0,0,.006*Bank);
        const double Angle=Rng.FRand()*PI;
        const double Radius=.011+.031*FMath::Square(Rng.FRand());
        const FVector Long=FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Radius;
        const FVector Short=FVector(-Long.Y,Long.X,0)*Rng.FRandRange(.48f,.91f);
        const FVector Top=Center+FVector(0,0,.005+Radius*Rng.FRandRange(.28f,.72f));
        const float Scale=Rng.FRandRange(.32f,1.62f);
        const auto Stone=(Soil ? FLinearColor(.133f,.085f,.053f) : FLinearColor(.16f,.143f,.123f))*Scale;
        const auto Foot=(Stone*.34f).ToFColor(true);
        const int V=Stones.Positions.Num();
        Stones.Vertex(Center+Long,Foot);
        Stones.Vertex(Center+Short,Foot);
        Stones.Vertex(Center-Long*.86,Foot);
        Stones.Vertex(Center-Short*.81,Foot);
        Stones.Vertex(Top+Long*.19+Short*.14,Stone.ToFColor(true));
        for(int J=0;J<4;++J)Stones.Triangle(V+J,V+4,V+(J+1)%4);
    };
    int Col=0;
    float Sum=0.f;
    for(int I=0;I<Count;I++){
        const float Rank=(I+Random.FRand())*Grid::Count/Count;
        auto Amount=[&](){return Wear ? Layer.Loose[Col] : 1.f;};
        while(Col<Grid::Count-1 && Sum+Amount()<=Rank){
            Sum+=Amount();
            ++Col;
        }
        const double Y=FMath::Clamp(Grid::Lateral(Col)+Grid::Pitch*
            (FMath::Clamp((Rank-Sum)/FMath::Max(.0001f,Amount()),0.f,1.f)-.5),-5.4,5.4);
        Chip(Y,FMath::Max(0.f,Amount()-1.f),Random);
    }
    // The surface texture represents buried fines. As banks form, expose
    // their coarser fragments in 3D. Reuse each cell's seed as it grows.
    if(!Wear)return;
    for(int J=1;J<Grid::Count-1;++J){
        const float Bank=Layer.Loose[J]-1.f;
        if(Bank<=.02f)continue;
        FRandomStream Pile(HashCombine(Row,Grid::Count+J));
        const int Fragments=FMath::FloorToInt(Bank*(Soil ? 1.3f : 3.2f)+Pile.FRand());
        for(int K=0;K<Fragments;++K){
            const double Y=Grid::Lateral(J)+Grid::Pitch*(Pile.FRand()-.5);
            Chip(Y,Bank,Pile);
        }
    }
}

void FMiniRallyRoad::DrawTracks(FPiece& Piece,USplineComponent* Path)
{
    // Keep the contact grid and the overlay separate. Project even the
    // newest marks onto the heights that are currently visible to the car.
    Piece.PendingPrints=false;
    auto* Surface=Piece.Mesh.Get();
    const auto* Section=Surface ? Surface->GetProcMeshSection(0) : nullptr;
    if(!Section)return;
    FRallyMesh Tracks,Stones;
    using Grid=FMiniRallyPrints;
    // Two scan lines share vertices. Empty cells generate no geometry.
    int Vertex[2][Grid::Count];
    float Coverage[2][Grid::Count];
    float Aggregate[2][Grid::Count];
    const FLinearColor Base=Piece.Soil ? FLinearColor(.096f,.052f,.022f) : FLinearColor(.156f,.114f,.058f);
    for(int I=Piece.Start;I<=Piece.End;++I){
        const int Line=I&1,Previous=Line^1;
        const auto& R=Rows[I];
        const auto& History=Prints[I==Rows.Num()-1 ? 0 : I];
        FRandomStream Dust(HashCombine(217,I));
        // Keep the straight start box clean. The older pair of grooves
        // varies independently on each side and follows the physical fade.
        float Tone[2];
        double Spread[2];
        for(int Side=0;Side<2;++Side){
            Tone[Side]=R.Fade*(.085f+.037f*FMath::Sin(.073f*I+Side*2.f)+Dust.FRandRange(-.028f,.028f));
            Spread[Side]=.24+.055*FMath::Sin(.12*I+Side)+Dust.FRandRange(-.05f,.05f);
        }
        for(int J=0;J<Grid::Count;++J){
            const double Y=Grid::Lateral(J);
            const int Side=Y>0;
            const double D=FMath::Abs(Y-R.Groove[Side]);
            const float Existing=Tone[Side]*float(1.-FMath::SmoothStep(.04,Spread[Side],D));
            const float New=WearEnabled ? History.Ink[J]/255.f : 0.f;
            Coverage[Line][J]=Existing+(1.-Existing)*New;
            Aggregate[Line][J]=WearEnabled ? History.Loose[J] : 1.f;
            Vertex[Line][J]=INDEX_NONE;
        }
        if(I==Piece.Start)continue;
        ScatterChips(Stones,*Section,Piece.Start,I,History,Piece.Soil,WearEnabled);
        auto Point=[&](int Row,int J){
            int& Index=Vertex[Row&1][J];
            if(Index!=INDEX_NONE)return Index;
            const double Y=Grid::Lateral(J);
            // Physical vertices are 20 cm apart, then 1 m on the shoulder.
            const double Column=RoadColumn(Y);
            const int K=FMath::Clamp(FMath::FloorToInt(Column),0,Width-2);
            const auto* Edge=Section->ProcVertexBuffer.GetData()+(Row-Piece.Start)*Width+K;
            const auto P=FMath::Lerp(Edge[0].Position,Edge[1].Position,Column-K);
            const float Density=Coverage[Row&1][J];
            // Stable flecks of grit along the broken edges. Never redraw the
            // same ground with new noise just because another wheel crossed it.
            FRandomStream Grit(HashCombine(Row,J));
            const float Grain=Grit.FRandRange(.58f,1.34f);
            const float Value=Grain*(.065f+.935f*FMath::Square(1.f-.96f*Density));
            Index=Tracks.Positions.Num();
            const float Gravel=Aggregate[Row&1][J];
            const float Bank=FMath::Max(0.f,Gravel-1.f);
            const float ToneAtPoint=FMath::Lerp(float(Edge[0].Color.A),float(Edge[1].Color.A),float(Column-K))/(255.f*.79f);
            const FColor Color=GroundMaterial.IsValid() ?
                RoadFields(Density,Gravel,Rows[Row].Soft,ToneAtPoint*(1.f+.19f*(Grain-1.f)*FMath::Min(1.f,Bank))) :
                (Base*Value*(1.f+.14f*Bank)).ToFColor(true);
            Tracks.Vertex((P+FVector(0,0,.36+.6*Bank))*.01,Color);
            return Index;
        };
        auto Marked=[&](int L,int J){
            return Coverage[L][J]>=.035f || FMath::Abs(Aggregate[L][J]-1.f)>.02f;
        };
        for(int J=0;J<Grid::Count-1;++J){
            if(!Marked(Previous,J) && !Marked(Previous,J+1) &&
               !Marked(Line,J) && !Marked(Line,J+1))continue;
            const int A=Point(I-1,J),B=Point(I-1,J+1),C=Point(I,J),D=Point(I,J+1);
            Tracks.Triangle(A,B,C);
            Tracks.Triangle(C,B,D);
        }
    }
    if(Path){
        if(auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color")))
        {
            Piece.Tracks=Tracks.Install(Path->GetOwner(),GroundMaterial.IsValid()?GroundMaterial.Get():Paint,false);
            Piece.Stones=Stones.Install(Path->GetOwner(),Paint,false);
            Piece.Stones->SetCastShadow(false);
            Piece.Stones->SetCullDistance(4500.f);
        }
    }else if(auto* Strips=Piece.Tracks.Get()){
        // Coverage can grow or shrink, so the visual topology changes. This
        // section has no collision and does not recook the actual road.
        for(auto& N:Tracks.Normals)N.Normalize();
        Strips->CreateMeshSection(0,Tracks.Positions,Tracks.Indices,Tracks.Normals,Tracks.UV,Tracks.Colors,{},false);
        if(auto* Chips=Piece.Stones.Get()){
            for(auto& N:Stones.Normals)N.Normalize();
            Chips->CreateMeshSection(0,Stones.Positions,Stones.Indices,Stones.Normals,Stones.UV,Stones.Colors,{},false);
        }
    }
}

float FMiniRallyRoad::PrintAt(const FVector& WorldCm) const
{
    if(!WearEnabled)return 0.f;
    const FTrack P=Locate(WorldCm);
    const int J=FMiniRallyPrints::Center+FMath::RoundToInt(P.Offset/FMiniRallyPrints::Pitch);
    return P.Row>=0 && J>=0 && J<FMiniRallyPrints::Count ? Prints[P.Row].Ink[J]/255.f : 0.f;
}

float FMiniRallyRoad::GravelAt(const FVector& WorldCm) const
{
    if(!WearEnabled)return 1.f;
    const FTrack P=Locate(WorldCm);
    const int J=FMiniRallyPrints::Center+FMath::RoundToInt(P.Offset/FMiniRallyPrints::Pitch);
    return P.Row>=0 && J>=0 && J<FMiniRallyPrints::Count ? Prints[P.Row].Loose[J] : 1.f;
}

void ACarPawn::SetRoadWear(bool Enabled)
{
    if(Enabled==bRoadWear)return;
    bRoadWear=Enabled;
    if(MiniRallyRoad)MiniRallyRoad->SetWear(Enabled);
    if(OnRally()){
        if(TireEffects)TireEffects->ResetEffects();
        ++SetupRevision;
        WriteSetupEvent();
    }
    if(!bTestMode){
        GConfig->SetBool(TEXT("VehicleLab.Rally"),TEXT("RoadWear"),Enabled,GGameUserSettingsIni);
        GConfig->Flush(false,GGameUserSettingsIni);
    }
}

void FMiniRallyRoad::SetWear(bool Enabled)
{
    if(WearEnabled==Enabled)return;
    WearEnabled=Enabled;
    Revision=INDEX_NONE;
    // Called with the car paused. Rebuild only changed sections. Retain
    // the cuts, ridges and prints so a comparison can be reversed.
    for(auto& Piece:Pieces)if(Piece.Worn)Publish(Piece);
}

void FMiniRallyRoad::Print(int Row,double From,double To,double TireWidth,float Load,float Slide)
{
    Prints[Row].Stamp(From,To,TireWidth,Load,Slide,Rows[Row].Soft>.5f);
    for(auto& Piece:Pieces)if((Row>=Piece.Start && Row<=Piece.End) || (Row==0 && Piece.End==Rows.Num()-1))
        Piece.PendingPrints=Piece.Worn=true;
}

FMiniRallyRoad::FTrack FMiniRallyRoad::Locate(const FVector& WorldCm) const
{
    if (Rows.Num()<2) return {};
    const FVector2D P=FVector2D(WorldCm-Origin)*.01;
    const int Best=Lookup.Find(P.X,P.Y,[&](int I){return (P-Rows[I].Center).SizeSquared();});
    if (Best==INDEX_NONE) return {};
    return {Best,FVector2D::DotProduct(P-Rows[Best].Center,Rows[Best].Right)};
}

FMiniRallyRoad::FContact FMiniRallyRoad::Contact(const FVector& WorldCm) const
{
    const FTrack Point=Locate(WorldCm);
    if(Point.Row==INDEX_NONE)return {};
    const double Col=FMath::Clamp(Middle+5.*Point.Offset,2.,double(Width-3));
    const int J=FMath::FloorToInt(Col);
    const float Fraction=float(Col-J);
    FReadScopeLock Guard(GripLock);
    const auto* Cell=Published.GetData()+Point.Row*Width+J;
    return {FMath::Lerp(Cell[0].Grip,Cell[1].Grip,Fraction),FMath::Lerp(Cell[0].WearMm,Cell[1].WearMm,Fraction),
        FMath::Lerp(Cell[0].RutMm,Cell[1].RutMm,Fraction)};
}

void FMiniRallyRoad::Stamp(int Row,double Offset,float Work)
{
    auto& R=Rows[Row];
    if(!R.Fade || FMath::Abs(Offset)>4.05)return;
    const float Pass=Work*R.Fade*(.0014f+.0016f*R.Soft);
    const float Limit=.018f+.016f*R.Soft;
    const int Center=Middle+FMath::RoundToInt(5.*Offset);
    for(int J=FMath::Max(2,Center-4);J<=FMath::Min(Width-3,Center+4);++J){
        auto& C=R.Cells[J];
        const double D=FMath::Abs(Across(J)-Offset);
        const float Sink=Pass*FMath::Exp(-FMath::Square(D/.24));
        const float Lift=.26f*Pass*FMath::Exp(-FMath::Square((D-.40)/.16));
        C.Cut+=Sink*(1.f-C.Cut/Limit);
        C.Heap=FMath::Clamp(C.Heap+Lift-1.5f*Sink,0.f,.009f);
    }
    for(auto& Piece:Pieces)if(Row>=Piece.Start && Row<=Piece.End)
        Piece.Dirty=Piece.Worn=true;
}

void FMiniRallyRoad::Drive(const ACarPawn& Car)
{
    if(!WearEnabled)return;
    if(Revision!=Car.SetupRevision){
        Revision=Car.SetupRevision;
        for(auto& Wheel:Last)Wheel={};
        // The transient decals disappear on reset, including ones in the
        // currently occupied section. Retain the prints on the existing mesh.
        for(auto& Piece:Pieces)if(Piece.PendingPrints)DrawTracks(Piece,nullptr);
    }
    for(int I=0;I<4;++I){
        const auto& W=Car.Movement()->GetWheelState(I);
        const FTrack Now=W.bIsValid && W.bInContact ? Locate(W.ContactPoint) : FTrack{};
        const FTrack Prev=Last[I];
        Last[I]=Now;
        const int Count=Rows.Num()-1;
        int Delta=Now.Row-Prev.Row;
        if(FMath::Abs(Delta)>Count/2)Delta-=FMath::Sign(Delta)*Count;
        // Integrate by distance crossed. Stopped wheels, airtime, resets and
        // teleports must not dig a hole or join two unrelated tire tracks.
        if(Now.Row<0 || Prev.Row<0 || FMath::Abs(Delta)>16 || FMath::Abs(Now.Offset-Prev.Offset)>3.)continue;
        const float Load=FMath::Clamp(float(W.SpringForce/275000.),0.f,1.8f);
        const float Slide=FMath::Clamp(float((FMath::Abs(W.SlipMagnitude)+FMath::Abs(W.SkidMagnitude))/600.),0.f,1.f);
        if(Load<=.02f)continue;
        const auto* Wheel=Car.Movement()->Wheels[I].Get();
        const double TireWidth=Wheel ? Wheel->WheelWidth*.01 : .28;
        if(!Delta){
            if(FMath::Abs(Now.Offset-Prev.Offset)>.015)
                Print(Now.Row,Prev.Offset,Now.Offset,TireWidth,Load,Slide);
            continue;
        }
        const double Step=(Now.Offset-Prev.Offset)/FMath::Abs(Delta);
        for(int N=1;N<=FMath::Abs(Delta);++N){
            const int Row=(Prev.Row+N*FMath::Sign(Delta)+Count)%Count;
            const double Y=FMath::Lerp(Prev.Offset,Now.Offset,double(N)/FMath::Abs(Delta));
            Stamp(Row,Y,Load*(1.f+Slide));
            Print(Row,Y-Step*.5,Y+Step*.5,TireWidth,Load,Slide);
        }
    }
    // Only refit behind the car, at most one section per game frame. There
    // is no moving collision under the wheels on the current pass.
    const int Here=FMath::RoundToInt(Car.TrackProgress*(Rows.Num()-1));
    for(auto& Piece:Pieces)if(Piece.Dirty || Piece.PendingPrints){
        const int Distance=FMath::Abs(Here-(Piece.Start+Piece.End)/2);
        if(FMath::Min(Distance,Rows.Num()-1-Distance)>(Piece.End-Piece.Start)/2+18){
            if(Piece.Dirty)Publish(Piece);
            else DrawTracks(Piece,nullptr);
            break;
        }
    }
}

void FMiniRallyRoad::Restore()
{
    Revision=INDEX_NONE;
    for(auto& P:Prints)P={};
    for(auto& R:Rows)for(auto& C:R.Cells)C.Cut=C.Heap=0;
    for(auto& Piece:Pieces)if(Piece.Worn){
        Publish(Piece);
        Piece.Worn=false;
    }
}
