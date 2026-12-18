#include "CarRallyStage.h"
#include "CarRoadSurface.h"
#include "CornerRoad.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SplineComponent.h"
#include "CarHillClimb.h"
#include "CarRallyKit.h"
#include "CarRallyMesh.h"
#include "CarRallyProps.h"
#include "CarVenues.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/MemoryReader.h"

namespace CarRallyStage
{
struct FDressing
{
    FString Id;
    FTransform Pose;
};

// MRS1: little-endian counts, UTF-8 metadata, then flat ENU arrays in metres.
// The crowned gravel grid includes the approach and runout on either side of timing.
struct FPack
{
    FString Key, Name;
    double Length=0;
    int32 Start=0, Finish=0;
    TArray<double> Splits;
    TArray<FHillPaceNote> Calls;
    TArray<FDressing> Props;
    TArray<FVector3f> Terrain, Gravel;
    TArray<int32> Faces;
    TArray<FVector4f> Trees;

    bool Metadata(const FString& Json)
    {
        TSharedPtr<FJsonObject> Root;
        FString Id;
        using FArray=TArray<TSharedPtr<FJsonValue>>;
        const FArray *Gates=nullptr,*Notes=nullptr,*Objects=nullptr;
        if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root) || !Root ||
            !Root->TryGetStringField(TEXT("id"),Id) || Id.IsEmpty() || Id.Len()>63 ||
            !Root->TryGetStringField(TEXT("name"),Name) || Name.IsEmpty() || Name.Len()>32 ||
            !Root->TryGetNumberField(TEXT("length_m"),Length) || !(Length>100 && Length<=50000) ||
            !Root->TryGetArrayField(TEXT("splits_m"),Gates) || Gates->IsEmpty() || Gates->Num()>4 ||
            !Root->TryGetArrayField(TEXT("calls"),Notes) || Notes->Num()>512 ||
            !Root->TryGetArrayField(TEXT("props"),Objects) || Objects->Num()>128) return false;
        for (TCHAR C : Id)
            if (!(C>='a' && C<='z') && !(C>='0' && C<='9') && C!='-') return false;
        Key=Id+TEXT("/forward");
        double Last=0;
        for (const auto& Gate : *Gates) {
            double M;
            if (!Gate->TryGetNumber(M) || !(Last<M && M<Length)) return false;
            Splits.Add(M);
            Last=M;
        }
        Last=-1;
        for (const auto& Note : *Notes) {
            const FArray* Row=nullptr;
            double M;
            FString Call;
            if (!Note->TryGetArray(Row) || Row->Num()!=2 || !(*Row)[0]->TryGetNumber(M) ||
                !(Last<M && M<=Length) || !(*Row)[1]->TryGetString(Call) || Call.IsEmpty() || Call.Len()>48) return false;
            Calls.Add(FHillPaceNote{M,M+3,false,EHillBend::Easy,0,Call});
            Last=M;
        }
        for (const auto& Item : *Objects) {
            const FArray* Row=nullptr;
            FString Asset;
            if (!Item->TryGetArray(Row) || Row->Num()!=5 || !(*Row)[0]->TryGetString(Asset) ||
                !Asset.StartsWith(TEXT("rallykit.")) || Asset.Len()>72) return false;
            double V[4];
            for (int32 I=0; I<4; ++I)
                if (!(*Row)[I+1]->TryGetNumber(V[I]) || !(FMath::Abs(V[I])<50000)) return false;
            Props.Add(FDressing{Asset,FTransform(FRotator(0,V[3],0),FVector(V[0],V[1],V[2])*100.)});
        }
        return true;
    }

    bool Read(const FString& Path,bool Geometry)
    {
        TArray<uint8> Bytes;
        if (IFileManager::Get().FileSize(*Path)>64*1024*1024 || !FFileHelper::LoadFileToArray(Bytes,*Path) ||
            Bytes.Num()<36 || FMemory::Memcmp(Bytes.GetData(),"MRS1",4)) return false;
        FMemoryReader In(Bytes);
        In.Seek(4);
        uint32 Checksum;
        int32 Size,Vertices,Triangles,Plants,Rows;
        In << Checksum << Size << Vertices << Triangles << Plants << Rows << Start << Finish;
        if (Checksum!=FCrc::MemCrc32(Bytes.GetData()+8,Bytes.Num()-8) ||
            Size<=0 || Size>131072 || Vertices<3 || Vertices>1000000 || Triangles<1 || Triangles>2000000 ||
            Plants<0 || Plants>200000 || Rows<4 || Rows>100000 || Start<1 || Finish<=Start || Finish>=Rows-1 ||
            Bytes.Num()!=36+Size+12*(Vertices+Triangles)+16*Plants+204*Rows) return false;
        FUTF8ToTCHAR Meta(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()+36),Size);
        if (!Metadata(FString(Meta.Length(),Meta.Get())) || FMath::Abs(Length-(Finish-Start))>Length*.1) return false;
        if (!Geometry) return true;
        In.Seek(36+Size);
        auto Array=[&](auto& Values,int32 Count) {
            Values.SetNumUninitialized(Count);
            In.Serialize(Values.GetData(),Count*sizeof(Values[0]));
        };
        Array(Terrain,Vertices);
        Array(Faces,Triangles*3);
        Array(Trees,Plants);
        Array(Gravel,Rows*17);
        if (In.IsError()) return false;
        for (int32 I : Faces) if (!Terrain.IsValidIndex(I)) return false;
        for (auto* Points : {&Terrain,&Gravel}) for (auto& P : *Points) {
            if (P.ContainsNaN() || P.GetAbsMax()>50000.f) return false;
            P.Y=-P.Y;
        }
        for (const auto& Tree : Trees)
            if (Tree.ContainsNaN() || !(Tree.W>0 && Tree.W<100) ||
                FMath::Max3(FMath::Abs(Tree.X),FMath::Abs(Tree.Y),FMath::Abs(Tree.Z))>50000) return false;
        for (int32 I=0; I<Rows; ++I) {
            const auto& P=Gravel[I*17+8];
            const double Width=FVector3f::Dist2D(P,Gravel[I*17]);
            if (Width<1 || Width>20) return false;
            if (I) {
                const double Step=FVector3f::Dist2D(P,Gravel[I*17-9]);
                if (Step<.4 || Step>2.) return false;
            }
        }
        return true;
    }
};

void Discover(TArray<FCarRoute>& Routes)
{
    FString Directory=FString(FPlatformProcess::UserHomeDir())/TEXT("MaineRacing/Stages");
    FParse::Value(FCommandLine::Get(),TEXT("RallyStageDir="),Directory);
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files,*(Directory/TEXT("*.mrstage")),true,false);
    Files.Sort();
    for (const auto& File : Files) {
        if (Routes.Num()>=128) break;
        const FString Path=Directory/File;
        FPack Pack;
        if (!Pack.Read(Path,false) || Routes.ContainsByPredicate([&](const auto& R){return R.Key==Pack.Key;})) {
            UE_LOG(LogTemp,Warning,TEXT("Skipping invalid or duplicate stage %s"),*Path);
            continue;
        }
        auto& Route=Routes.AddDefaulted_GetRef();
        Route.Key=Pack.Key;
        Route.Name=Pack.Name;
        Route.StageFile=Path;
        Route.Source=ECarRouteSource::RallyStage;
        Route.Topology=ECarTopology::PointToPoint;
        Route.Surfaces.Add(TEXT("gravel"));
        Route.LengthM=Pack.Length;
        Route.Description=TEXT("Point-to-point gravel rally");
        Route.Summary=FString::Printf(TEXT("%.2f KM   /   GRAVEL"),Pack.Length*.001);
    }
}

#include "Pond.inl"

static void PlantForest(ACarHillCourse& Course,const FPack& Pack,const Pond::FLook& Look)
{
    const TCHAR* Ids[]={TEXT("tree.spruce"),TEXT("tree.fir"),TEXT("tree.paper-birch"),TEXT("tree.maple")};
    // Keep the full canopy. Only the roadside band needs to render into shadow maps.
    const bool Morton=Look.Tag==TEXT("Morton") && !Look.Grid.IsEmpty();
    TArray<FTransform> Groups[8];
    FRandomStream Seed(2021);
    for (const auto& Tree : Pack.Trees) {
        const FVector Base(Tree.X*100.,-Tree.Y*100.,Tree.Z*100.);
        if (Pack.Props.ContainsByPredicate([&](const auto& Prop) {
            return FVector::DistSquared2D(Base,Prop.Pose.GetLocation())<FMath::Square(325.);
        })) continue;
        const int32 Species=Seed.RandRange(0,3);
        const bool Distant=Morton && Look.Margin(Pack,Base*.01)>24.;
        Groups[Species+(Distant?4:0)].Emplace(FRotator(0,Seed.FRandRange(0,360),0),Base,FVector(Tree.W*100.));
    }
    for (int32 I=0; I<(Morton?8:4); ++I) {
        auto* Mesh=CarSharedAssets::LoadMesh(Ids[I%4]);
        if (!Mesh) continue;
        UHierarchicalInstancedStaticMeshComponent* Forest;
        if (I<4) {
            Forest=Course.Forest[I].Get();
            Forest->UnregisterComponent();
        } else {
            Forest=NewObject<UHierarchicalInstancedStaticMeshComponent>(&Course);
            Forest->SetupAttachment(Course.GetRootComponent());
            Forest->SetMobility(EComponentMobility::Static);
            Forest->SetCollisionProfileName(TEXT("NoCollision"));
            Forest->SetCastShadow(false);
            Course.Forest.Add(Forest);
        }
        Forest->SetStaticMesh(Mesh);
        Forest->SetCullDistances(30000,60000);
        const auto Bounds=Mesh->GetBoundingBox();
        for (auto& Tree : Groups[I]) {
            const double Scale=Tree.GetScale3D().X/FMath::Max(1.,Bounds.GetSize().Z);
            Tree.SetScale3D(FVector(Scale));
            Tree.AddToTranslation(FVector(0,0,-Bounds.Min.Z*Scale-20.));
        }
        Forest->AddInstances(Groups[I],false,false,false);
        Forest->RegisterComponent();
    }
}

// The terrain export is densest along the road. Plant at its actual sample
// heights and keep the travel lane, timing areas and junction dressing clear.
static void PlantVerge(ACarHillCourse& Course,const FPack& Pack)
{
    auto Cell=[](const FVector3f& P) {
        return FIntPoint(FMath::FloorToInt(P.X/12.f),FMath::FloorToInt(P.Y/12.f));
    };
    TMap<FIntPoint,TArray<int32>> Rows;
    for (int32 I=8; I<Pack.Gravel.Num(); I+=17) Rows.FindOrAdd(Cell(Pack.Gravel[I])).Add(I);
    TArray<FTransform> Grass, Chips;
    FRandomStream Seed(574);
    for (const auto& P : Pack.Terrain) {
        const auto Tile=Cell(P);
        int32 Nearest=INDEX_NONE;
        float Best=144.f;
        for (int X=-1; X<=1; ++X) for (int Y=-1; Y<=1; ++Y) {
            const auto* Candidates=Rows.Find(Tile+FIntPoint(X,Y));
            if (!Candidates) continue;
            for (int32 I : *Candidates) {
                const float D=FVector3f::DistSquared2D(P,Pack.Gravel[I]);
                if (D<Best) { Best=D; Nearest=I; }
            }
        }
        if (Nearest==INDEX_NONE) continue;
        const float Margin=FMath::Sqrt(Best)-FVector3f::Dist2D(Pack.Gravel[Nearest],Pack.Gravel[Nearest-8]);
        if (Margin<.12f || Margin>5.f) continue;
        const FVector Base=FVector(P)*100.;
        if (Pack.Props.ContainsByPredicate([&](const auto& Prop) {
            return FVector::DistSquared2D(Base,Prop.Pose.GetLocation())<FMath::Square(180.);
        })) continue;
        const bool Verge=Margin>.75f;
        if (Seed.FRand()>(Verge?.48f:.28f)) continue;
        auto& Instances=Verge?Grass:Chips;
        if (Instances.Num()<22000) {
            const double Scale=Seed.FRandRange(.48f,1.15f);
            Instances.Emplace(FRotator(0,Seed.FRandRange(0,360),0),Base-FVector(0,0,Verge?7:2),
                FVector(Scale));
        }
    }
    auto Add=[&](int32 Slot,const TCHAR* Id,const TArray<FTransform>& Instances) {
        auto* Mesh=CarSharedAssets::LoadMesh(Id);
        if (!Mesh) return;
        auto* Batch=Course.Roadside[Slot].Get();
        Batch->UnregisterComponent();
        Batch->SetStaticMesh(Mesh);
        Batch->AddInstances(Instances,false,false,false);
        Batch->RegisterComponent();
    };
    Add(0,TEXT("grass.woodland"),Grass);
    Add(3,TEXT("road.gravel"),Chips);
}

static void Dress(ACarHillCourse& Course,const FPack& Pack)
{
    TMap<FString,FString> Models;
    TSet<FString> Placed;
    if (CarRallyKit::ReadModels(Models)) {
        int64 Remaining=64*1024*1024;
        for (const auto& Prop : Pack.Props) {
            const FString* Hash=Models.Find(Prop.Id);
            if (!Hash) continue;
            const FString Model=FPaths::ProjectSavedDir()/TEXT("RallyKit/models")/(*Hash+TEXT(".rkm"));
            const int64 Bytes=IFileManager::Get().FileSize(*Model);
            if (Bytes<=0 || Bytes>Remaining) continue;
            if (CarRallyProps::Place(&Course,Prop.Id,Prop.Pose,*Hash)) {
                Placed.Add(Prop.Id);
                Remaining-=Bytes;
            }
        }
    }
    // Timing is independent of the optional scenery. Provide start and finish
    // landmarks with the built-in assets when the control boards are absent.
    for (int32 I : {0,Course.Road.Num()-1}) {
        const bool Start=I==0;
        if (Placed.Contains(Start?TEXT("rallykit.start-board"):TEXT("rallykit.finish-board"))) continue;
        const FVector Along=Course.Road[Start?1:I]-Course.Road[Start?0:I-1];
        CarRallyProps::Place(&Course,Start?TEXT("rally.start"):TEXT("rally.finish"),
            FTransform(FRotator(0,Along.Rotation().Yaw,0),Course.Road[I]),FString());
    }
}

#include "LoopForest.inl"

ACarHillCourse* Spawn(UWorld* World,const FCarRoute& Route)
{
    FPack Pack;
    if (!Pack.Read(Route.StageFile,true) || Pack.Key!=Route.Key || Pack.Length!=Route.LengthM) return nullptr;
    auto* Gravel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Gravel.M_Gravel"));
    auto* Loose=LoadObject<UPhysicalMaterial>(nullptr,CarRoadSurface::GravelPath);
    auto* Soil=LoadObject<UPhysicalMaterial>(nullptr,CarRoadSurface::SoilPath);
    if (!Gravel || !Loose || !Soil) return nullptr;
    auto* Course=World->SpawnActor<ACarHillCourse>(FVector(0,3000000,0),FRotator::ZeroRotator);
    if (!Course) return nullptr;
    Course->DistanceM=Pack.Length;
    Course->SplitStations=Pack.Splits;
    for (int32 I=0; I<Pack.Splits.Num(); ++I)
        Course->SplitNames.Add(FString::Printf(TEXT("Split %d"),I+1));
    Course->PaceNotes=MoveTemp(Pack.Calls);
    for (int32 I=Pack.Start; I<=Pack.Finish; ++I) {
        const FVector P=FVector(Pack.Gravel[I*17+8])*100.;
        Course->Road.Add(P);
        Course->StageHalfWidthCm.Add(FVector::Dist2D(P,FVector(Pack.Gravel[I*17])*100.));
        if (I==Pack.Start) Course->MinElevationCm=Course->MaxElevationCm=P.Z;
        Course->MinElevationCm=FMath::Min(Course->MinElevationCm,P.Z);
        Course->MaxElevationCm=FMath::Max(Course->MaxElevationCm,P.Z);
    }
    CornerRoad::Site(false).Reset();
    if(CornerRoad::Enabled() && CornerRoad::Known(Pack.Key)){
        auto Map=MakeShared<CornerRoad::FMap,ESPMode::ThreadSafe>();
        Map->Origin=Course->GetActorLocation();
        for(int J=0;J<Course->Road.Num();++J)Map->Nodes.Add(CornerRoad::FNode{FVector2D(Course->Road[J])*.01,Course->StageHalfWidthCm[J]*.01,0.});
        Map->Finish(Pack.Length,false,Pack.Length>3000.?2:1);
        CornerRoad::Site(false)=Map;
    }
    Pond::FLook Look;
    const bool Enhanced=Look.Init(Pack);
    TArray<float> Margins;
    if(Enhanced)Margins.Reserve(Pack.Terrain.Num());
    FRallyMesh Floor, Road;
    for (const auto& P : Pack.Terrain) {
        const float Weight=.5f+.28f*FMath::Sin(.39f*P.X+.13f*P.Y)+.2f*FMath::Sin(P.Y*.91f);
        const FLinearColor Turf=FMath::Lerp(FLinearColor(.19f,.16f,.14f),FLinearColor(.13f,.29f,.10f),Weight);
        if(Enhanced){
            const double D=Look.Margin(Pack,FVector(P));
            Margins.Add(float(D));
            Floor.Vertex(FVector(P),Pond::FLook::Soil(FVector(P),D));
        } else Floor.Vertex(FVector(P),Turf.ToFColor(false));
    }
    // ENU winding already matches Unreal after the north-axis reflection.
    for (int32 I=0; I<Pack.Faces.Num(); I+=3)
        Floor.Triangle(Pack.Faces[I],Pack.Faces[I+1],Pack.Faces[I+2]);
    Floor.Install(Course,Enhanced?Look.Bank:Gravel,true,Soil);
    // Darken the compacted wheel paths and shoulders without moving the collision surface.
    for (int32 I=0; I<Pack.Gravel.Num(); ++I) {
        const auto& P=Pack.Gravel[I];
        const auto& Center=Pack.Gravel[I-I%17+8];
        const float Lateral=FVector3f::Dist2D(P,Center);
        const float Rut=FMath::Exp(-FMath::Square((Lateral-.83f)/.41f));
        const float Shoulder=FMath::SmoothStep(5.f,8.f,float(FMath::Abs(I%17-8)));
        const float Tone=1.f-.32f*Rut-.46f*Shoulder+.055f*FMath::Sin(P.X*1.6f+P.Y);
        Road.Vertex(FVector(P),(FLinearColor(.62f,.68f,.93f)*Tone).ToFColor(false));
        if(Enhanced)Pond::FLook::Surfacing(Road,Pack,I);
        const auto& Profile=CornerRoad::Site(false);
        const int J=I/17-Pack.Start;
        if(Profile && Profile->Nodes.IsValidIndex(J)){
            const auto Axis=Profile->Nodes[FMath::Min(J+1,Profile->Nodes.Num()-1)].P-Profile->Nodes[FMath::Max(J-1,0)].P;
            const FVector2D D(P.X-Center.X,P.Y-Center.Y);
            const auto Mix=Profile->Row(J,(Axis.X*D.Y-Axis.Y*D.X)<0?-Lateral:Lateral);
            auto& Color=Road.Colors.Last();
            Color.R=uint8(Color.R*(1.f-.30f*Mix.Soil-.83f*Mix.Wet-.50f*Mix.Paved));
            Color.G=uint8(Color.G*(1.f-.58f*Mix.Paved-.42f*Mix.Soil));
            Color.B=FMath::Max(Color.B,uint8(232.f*Mix.Soil));
        }
    }
    for (int32 I=0; I<Pack.Gravel.Num()-17; ++I) {
        if (I%17==16) continue;
        Road.Triangle(I,I+17,I+18);
        Road.Triangle(I,I+18,I+1);
    }
    Road.Install(Course,Enhanced?Look.Track:Gravel,true,Loose);
    PlantForest(*Course,Pack,Look);
    if(Enhanced){
        Pond::Meadow(*Course,Pack,Look,Margins);
        Pond::Atmosphere(*Course,Look);
    } else PlantVerge(*Course,Pack);
    Dress(*Course,Pack);
    return Course;
}
}
