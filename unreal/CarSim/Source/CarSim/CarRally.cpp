#include "CarLab.h"
#include "CarRoadSurface.h"
#include "CornerRoad.h"
#include "SurfaceLab.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "CarRallyMesh.h"
#include "MiniRallyRoad.h"
#include "CarVenues.h"
#include "CarCone.h"
#include "CarDirtGround.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SplineComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"
#include "Dom/JsonObject.h"

namespace CarRallyStage {bool FinishForest(AActor*,USplineComponent*,FRallyMesh&,UMaterialInterface*);}

namespace
{
// Course design in metres. Both the forest floor and road follow this relief.
double Terrain(double X,double Y)
{
    const double Rise=2.8*FMath::Sin(.026*X)*FMath::Cos(.019*Y)+2.0*FMath::Sin(.035*Y)
                    + .65*FMath::Sin(.058*X+.044*Y);
    return Rise*FMath::SmoothStep(6.,48.,FMath::Sqrt(X*X+Y*Y)); // level start box
}

UInstancedStaticMeshComponent* Instances(AActor* Owner,const TCHAR* Name,bool Forest=false)
{
    auto* Asset=CarSharedAssets::LoadMesh(Name);
    UInstancedStaticMeshComponent* Group=Forest ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner)
                                               : NewObject<UInstancedStaticMeshComponent>(Owner);
    Group->SetupAttachment(Owner->GetRootComponent());
    Group->SetMobility(EComponentMobility::Static);
    if(Forest)Group->SetCullDistances(28000,48000);
    Group->SetStaticMesh(Asset);
    Group->SetCollisionProfileName(TEXT("NoCollision"));
    Group->SetGenerateOverlapEvents(false);
    Group->SetCanEverAffectNavigation(false);
    return Group;
}

// Separate simple shapes keep the car clear of the canopy and prevent
// suspension rays from climbing invisible boxes. One instance per obstacle.
UInstancedStaticMeshComponent* Blockers(AActor* Owner,FName Name)
{
    auto* Group=NewObject<UInstancedStaticMeshComponent>(Owner,Name);
    Group->SetupAttachment(Owner->GetRootComponent());
    Group->SetMobility(EComponentMobility::Static);
    Group->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Group->SetVisibility(false);
    Group->SetHiddenInGame(true);
    Group->SetCastShadow(false);
    Group->SetCanEverAffectNavigation(false);
    Group->SetGenerateOverlapEvents(false);
    Group->SetCollisionObjectType(ECC_WorldStatic);
    Group->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Group->SetCollisionResponseToAllChannels(ECR_Ignore);
    Group->SetCollisionResponseToChannel(ECC_Vehicle,ECR_Block);
    auto* Solid=NewObject<UPhysicalMaterial>(Group);
    Solid->Restitution=0.f;
    Solid->bOverrideRestitutionCombineMode=true;
    Solid->RestitutionCombineMode=EFrictionCombineMode::Min;
    Group->SetPhysMaterialOverride(Solid);
    return Group;
}

void DressCourse(AActor* Owner,USplineComponent* Path)
{
    FRandomStream Seed(381);
    auto* Fir=Instances(Owner,TEXT("tree.fir"),true);
    auto* Spruce=Instances(Owner,TEXT("tree.spruce"),true);
    auto* Birch=Instances(Owner,TEXT("tree.paper-birch"),true);
    auto* Grass=Instances(Owner,TEXT("grass.woodland"));
    auto* Rock=Instances(Owner,TEXT("rock.granite"));
    auto* Trunks=Blockers(Owner,TEXT("ForestTrunks"));
    auto* Boulders=Blockers(Owner,TEXT("ForestBoulders"));
    auto* Gate=Blockers(Owner,TEXT("ForestGate"));
    Grass->SetCullDistances(5500,8500);
    Rock->SetCullDistances(8000,13000);
    const auto Local=ESplineCoordinateSpace::Local;
    auto Clear=[&](FVector P,double MinM){
        const FVector World=Path->GetComponentTransform().TransformPosition(100.*P);
        const FVector Nearest=Path->FindLocationClosestToWorldLocation(World,ESplineCoordinateSpace::World);
        return FVector::Dist2D(World,Nearest)>=100.*MinM;
    };
    auto Place=[&](UInstancedStaticMeshComponent* Group,FVector P,float Scale){
        if(!Group->GetStaticMesh())return;
        P.Z=Terrain(P.X,P.Y)-.33;
        const FTransform Pose(FRotator(0,Seed.FRandRange(0,360),0),P*100.,FVector(Scale));
        Group->AddInstance(Pose);
        if(Group==Grass)return;
        if(Group==Rock){
            // Sit inside the sloped edges, with the same pivot, yaw and scale
            // as the visible granite. Dimensions below scale a one-metre cube.
            const auto Bounds=Group->GetStaticMesh()->GetBoundingBox();
            const FVector Size=Bounds.GetSize()*FVector(.0076,.0076,.0088)*Scale;
            Boulders->AddInstance(FTransform(Pose.GetRotation(),Pose.TransformPosition(Bounds.GetCenter()),Size));
        }else{
            const double Width=(Group==Birch ? .24 : .34)*Scale;
            Trunks->AddInstance(FTransform(FQuat::Identity,P*100.+FVector(0,0,165),FVector(Width,Width,3.8)));
        }
    };
    // Reject trees near any leg of the loop, including the inside of hairpins.
    for(int32 I=0;I<4900;++I){
        // Preserve the Win64 layout. Constructor argument evaluation order
        // varies across compilers, and rejection affects every subsequent draw.
        const double Y=Seed.FRandRange(-95,275);
        const double X=Seed.FRandRange(-165,295);
        FVector P(X,Y,0);
        if(!Clear(P,12.2+2.*FMath::Sin(P.X*.07+P.Y*.05)))continue;
        Place(I%6==0 ? Birch : I%2 ? Fir : Spruce,P,Seed.FRandRange(.58f,1.33f));
    }

    FRallyMesh Signs;
    const FColor Orange(255,83,12),White(248,246,235),Black(26,30,31);
    auto* Chips=Instances(Owner,TEXT("road.gravel"));
    Chips->SetCullDistances(2800,5200);
    for(float D=0;D<Path->GetSplineLength();D+=100.f){
        const FVector P=Path->GetLocationAtDistanceAlongSpline(D,Local)*.01;
        const FRotator Yaw(0,Path->GetDirectionAtDistanceAlongSpline(D,Local).Rotation().Yaw,0);
        for(int Side:{-1,1}){
            const FVector Out=Yaw.RotateVector(FVector(0,Side,0));
            const float Patch=.5f+.5f*FMath::Sin(D*.0034f+Side*2.f);
            for(int I=0;I<3+int(8*Patch);++I){
                const FVector Scatter=Yaw.Vector()*Seed.FRandRange(-1.4f,1.4f);
                const float Size=Seed.FRandRange(.55f,1.1f+Patch);
                const double Offset=Seed.FRandRange(5.8f,10.f);
                Place(Grass,P+Scatter+Out*Offset,Size);
            }
            FVector Chip=P+Out*Seed.FRandRange(3.9f,5.2f);
            Chip.Z=Terrain(Chip.X,Chip.Y)-.035;
            Chips->AddInstance(FTransform(Yaw,Chip*100.,FVector(Seed.FRandRange(.6f,1.4f))));
            if(Seed.FRand()<.065f){
                const FVector Bank=P+Out*Seed.FRandRange(10.6f,12.4f);
                for(int32 J=0;J<6;++J){
                    const double Along=Seed.FRandRange(-3,3);
                    const double Across=Seed.FRandRange(-.6f,1.7f);
                    const FVector Stone=Bank+Yaw.Vector()*Along+Out*Across;
                    if(Clear(Stone,10.))Place(Rock,Stone,J<2 ? Seed.FRandRange(1.2f,1.65f) : Seed.FRandRange(.55f,1.05f));
                }
            }
        }
    }
    for(auto* Group:{Fir,Spruce,Birch,Grass,Rock,Chips}){
        Group->RegisterComponent();
        if(auto* Trees=Cast<UHierarchicalInstancedStaticMeshComponent>(Group))
            Trees->BuildTreeIfOutdated(false,false);
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("ForestSurvey"))){
        FString Canopy;
        for(auto* Group:{Fir,Spruce,Birch}){
            if(!Group->GetStaticMesh()) continue;
            for(int32 I=0;I<Group->GetInstanceCount();++I){
                FTransform Pose;
                if(!Group->GetInstanceTransform(I,Pose,false))continue;
                const FVector P=Pose.GetLocation()*.01;
                const double Height=Group->GetStaticMesh()->GetBoundingBox().GetSize().Z*Pose.GetScale3D().Z*.01;
                Canopy+=FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f\n"),P.X,P.Y,P.Z,Height);
            }
        }
        FFileHelper::SaveStringToFile(Canopy,*(FPaths::ProjectSavedDir()/TEXT("forest.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }
    // Compare actual collision instances, in insertion order and course-local coordinates.
    if(FParse::Param(FCommandLine::Get(),TEXT("SceneryAudit"))){
        FString Rows=TEXT("kind,index,x_m,y_m,z_m,yaw_deg,sx,sy,sz\n");
        for(auto* Group:{Trunks,Boulders}){
            for(int32 I=0;I<Group->GetInstanceCount();++I){
                FTransform Pose;
                if(!Group->GetInstanceTransform(I,Pose,false)){
                    UE_LOG(LogTemp,Error,TEXT("Missing scenery transform %d"),I);
                    return;
                }
                const FVector P=Pose.GetLocation()*.01;
                const FVector Scale=Pose.GetScale3D();
                Rows+=FString::Printf(TEXT("%s,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n"),
                    Group==Trunks?TEXT("tree"):TEXT("boulder"),I,P.X,P.Y,P.Z,
                    Pose.Rotator().Yaw,Scale.X,Scale.Y,Scale.Z);
            }
        }
        if(!FFileHelper::SaveStringToFile(Rows,*(FPaths::ProjectSavedDir()/TEXT("scenery.csv")),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            UE_LOG(LogTemp,Error,TEXT("Could not save scenery audit"));
    }
    // Checkered gantry marks the timing line from either direction.
    for(int Side:{-1,1}){
        Signs.Box(FVector(0,Side*7.65,2),FRotator::ZeroRotator,FVector(.25,.25,4.6),Black);
        Signs.Box(FVector(0,Side*7.65,1.1),FRotator::ZeroRotator,FVector(.27,.27,2.2),Orange);
        Gate->AddInstance(FTransform(FQuat::Identity,FVector(0,Side*765,200),FVector(.27,.27,4.6)));
    }
    for(auto* Group:{Trunks,Boulders,Gate})Group->RegisterComponent();
    for(int Row=0;Row<2;++Row)for(int Col=0;Col<34;++Col)
        Signs.Box(FVector(0,(Col-16.5)*.45,4.3+.45*Row),FRotator::ZeroRotator,
            FVector(.23,.45,.45),(Col+Row)%2 ? White : Black);
    if(auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color")))
        Signs.Install(Owner,Paint,false);
}
}

USplineComponent* ACarPawn::BuildRallyCourse()
{
    const auto& Route=FCarVenueRegistry::Get().Base(ECarRouteSource::Rally);
    if (Route.ControlPointsM.IsEmpty()) return nullptr;
    auto* Gravel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Gravel.M_Gravel"));
    auto* Earth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Highlands.M_Highlands"));
    auto* Soil=LoadObject<UPhysicalMaterial>(nullptr,CarRoadSurface::SoilPath);
    if(!Gravel || !Earth || !Soil)return nullptr;
    auto* Site=GetWorld()->SpawnActor<AActor>();
    if(!Site)return nullptr;
    auto* Path=NewObject<USplineComponent>(Site);
    Site->SetRootComponent(Path);
    Path->SetMobility(EComponentMobility::Static);
    Path->SetWorldLocation(FVector(-200000,0,2000));
    Path->SetDrawDebug(false);
    Path->ClearSplinePoints(false);
    for(const auto& P:Route.ControlPointsM)
        Path->AddSplinePoint(100.*FVector(P.X,P.Y,Terrain(P.X,P.Y)),ESplineCoordinateSpace::Local,false);
    Path->SetClosedLoop(Route.Topology==ECarTopology::Loop);
    Path->RegisterComponent();

    FRallyMesh Floor;
    for(int X=-240;X<=370;X+=2){
        for(int Y=-170;Y<=350;Y+=2)
            Floor.Vertex(FVector(X,Y,Terrain(X,Y)-.32),FColor::White);
        Floor.Connect(261);
    }


    // Preserve the gravel grain on the darker soil but use its own contact
    // material. All wheel traces hit the same mesh the driver sees.
    auto* Dirt=UMaterialInstanceDynamic::Create(Gravel,Site);
    if (!Dirt) {
        Site->Destroy();
        return nullptr;
    }
    Dirt->PhysMaterial=Soil;
    Dirt->bOverridePhysMaterial=true;
    const float Length=Path->GetSplineLength();
    auto Road=MakeShared<FMiniRallyRoad,ESPMode::ThreadSafe>();
    if (!Road->Build(*Path,Gravel,Dirt,Route.SoilStartPct,Route.SoilEndPct,Terrain)) {
        Site->Destroy();
        return nullptr;
    }
    MiniRallyRoad=Road;
    MiniRallyRoad->SetWear(bRoadWear);
    DressCourse(Site,Path);
    if(!CarRallyStage::FinishForest(Site,Path,Floor,Earth))Floor.Install(Site,Earth);
    else {
        TArray<UInstancedStaticMeshComponent*> Groups;
        Site->GetComponents(Groups);
        auto* Grass=CarSharedAssets::LoadMesh(TEXT("grass.woodland"));
        for(auto* Group:Groups)if(Grass && Group->GetStaticMesh()==Grass)Group->SetVisibility(false);
    }
    CarSharedAssets::Place(Site,Route.Objects,Length*.01,[&](double Station, double Offset) {
        const auto Local=ESplineCoordinateSpace::Local;
        const float D=float(Station*100.);
        FVector Base=Path->GetLocationAtDistanceAlongSpline(D,Local)
            +Offset*100.*Path->GetRightVectorAtDistanceAlongSpline(D,Local);
        Base.Z=Terrain(Base.X*.01,Base.Y*.01)*100.;
        return FTransform(Path->GetDirectionAtDistanceAlongSpline(D,Local).Rotation(),Base);
    });
    return Path;
}

void ACarPawn::JumpStart()
{
    if(!bDirtPad || !DirtSite || bSurfaceSite)return;
    const FTransform Grid=StartTransform;
    StartTransform=FTransform(FRotator::ZeroRotator,DirtSite->GetActorLocation()+FVector(-6000,DirtGround::JumpY*100.,15));
    ResetCar();
    StartTransform=Grid;
    Movement()->SetHandbrakeInput(false);
}

void ACarPawn::NextSurface()
{
    SurfaceLane=bDirtPad && bSurfaceSite?(SurfaceLane+1)%SurfaceLab::Count:0;
    StartDirtPad(false,true);
}
void ACarPawn::PreviousSurface()
{
    SurfaceLane=bDirtPad && bSurfaceSite?(SurfaceLane+SurfaceLab::Count-1)%SurfaceLab::Count:SurfaceLab::Count-1;
    StartDirtPad(false,true);
}
void ACarPawn::CycleSurfaceTire()
{
    if(!bDirtPad || !bSurfaceSite)return;
    TireType=ECarTire((int(TireType)+1)%int(ECarTire::Count));
    StartDirtPad(false,true);
}
void ACarPawn::StartDirtPad(bool Winter,bool Lab)
{
    if (Tour.Active || Study.Active() || SpringComparison.Active) return;
    if(!IsValid(DirtSite) || Winter!=bWinterPad || Lab!=bSurfaceSite) {
        // Keep the current venue and season until its replacement is usable.
        if(!GetWorld()){GarageMessage=TEXT("Pad world unavailable.");return;}
        auto* Gravel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Gravel.M_Gravel"));
        auto* Soil=LoadObject<UPhysicalMaterial>(nullptr,CarRoadSurface::SoilPath);
        auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color"));
        if (!Gravel || !Soil || !Paint) { GarageMessage=TEXT("Dirt pad materials unavailable."); return; }
        auto* Candidate=GetWorld()->SpawnActor<AActor>();
        if (!Candidate) { GarageMessage=TEXT("Cannot create the new pad."); return; }
        auto* Root=NewObject<USceneComponent>(Candidate);
        Candidate->SetRootComponent(Root);
        Root->SetMobility(EComponentMobility::Static);
        Root->SetWorldLocation((Lab?SurfaceLab::Origin:DirtGround::Origin)+FVector(0,0,Winter?DirtGround::SnowCm:0.));
        Root->RegisterComponent();
        auto* Clay=UMaterialInstanceDynamic::Create(Gravel,Candidate);
        if (!Clay || !Root->IsRegistered()) {
            Candidate->Destroy();
            GarageMessage=TEXT("Cannot initialize the new pad.");
            return;
        }
        Clay->PhysMaterial=Soil;
        Clay->bOverridePhysMaterial=true;

        FRandomStream Random(273);
        FRallyMesh Marks;
        const FColor Chalk=Winter ? FColor(31,75,109) : FColor(236,221,168);
        const FColor Orange(255,66,8),Black(20,24,25);
        auto Cone=[&](FVector P,FColor Color) {
            UCarCone::Place(Candidate,Root->GetComponentLocation()+P*100.,Color);
        };
        if(Lab){
            #include "SurfaceLanes.inl"
        }else{
        // Keep the mirrored flat tests, with a separate bank at the far end.
        for(int Side:{-1,1}) {
            FRallyMesh Ground;
            const FLinearColor Tint=Winter ? FLinearColor(.70f,.81f,.94f) :
                Side>0 ? FLinearColor(.58f,.34f,.19f) : FLinearColor(.75f,.78f,.91f);
            UMaterialInterface* Base=Side>0 ? Clay : Gravel;
            UMaterialInterface* Finish=Winter ? Paint : Base;
            for(int X=-270;X<=270;X+=2) {
                for(int I=0;I<=220;I+=2) {
                    const int Y=Side>0 ? I : I-220;
                    const double Rim=FMath::SmoothStep(249.,269.,double(FMath::Max(FMath::Abs(X),FMath::Abs(Y)+50)));
                    const double Bowl=(FVector2D(X,Y)-DirtGround::Bank).Size();
                    const double H=Rim*(6.+2.*FMath::Sin(X*.09)+2.*FMath::Cos(Y*.14))+DirtGround::BankHeight(Bowl)+DirtGround::JumpHeight(X,Y);
                    // Worn arcs and compacted wheel paths are part of the
                    // surface color. They have no collision or friction seams.
                    const float Across=FMath::Abs(Y);
                    const float Ring=FMath::Abs(FVector2D(FMath::Abs(X-10)-45,Across-95).Size()-45.);
                    const float Slalom=FMath::Abs(Across-25-3*FMath::Cos(PI*X/20));
                    const float Lane=FMath::Abs(Across-163);
                    const float Line=FMath::Min(FMath::Min3(Ring,Slalom,Lane),float(FMath::Abs(Bowl-DirtGround::Radius)));
                    const float Wear=1.f-FMath::SmoothStep(1.f,4.5f,Line);
                    const float Tone=Random.FRandRange(.89f,1.06f)+.055f*FMath::Sin(.14f*X+.2f*Y)-.25f*Wear;
                    Ground.Vertex(FVector(X,Y,H),(Tint*Tone).ToFColor(false));
                }
                Ground.Connect(111);
            }
            const auto* Surface=Ground.Install(Candidate,Finish,true,Base->GetPhysicalMaterial());
            if(!Surface || !Surface->IsRegistered()) {
                Candidate->Destroy();
                GarageMessage=TEXT("Cannot install the pad surface.");
                return;
            }
            for(int Edge:{-1,1}) {
                FRallyMesh Ruts;
                for(int X=-173;X<=-79;++X) {
                    const double Center=95.*Side+Edge*.88+.095*FMath::Sin(X*.18);
                    for(int J=-4;J<=4;++J) {
                        const float Amount=(1.f-FMath::Abs(J)*.25f)*Random.FRandRange(.22f,.47f);
                        Ruts.Vertex(FVector(X,Center+J*.14,.004),(Tint*(1.f-Amount)).ToFColor(false));
                    }
                    Ruts.Connect(9);
                }
                Ruts.Install(Candidate,Finish,false);
            }
            const FColor Color=Side>0?Orange:FColor(20,150,218);
            const int Y=95*Side;
            // Two 45 m radii meeting at a common tangent for figure eights.
            for(int X:{-35,55}) {
                Cone(FVector(X,Y,0),Color);
                for(int I=0;I<72;++I) {
                    const double A=I*PI/36;
                    const FVector N(FMath::Cos(A),FMath::Sin(A),0);
                    const FVector P=FVector(X,Y,0)+45.*N;
                    Marks.Box(P+FVector(0,0,.005),FRotator(0,I*5,0),FVector(.19,2.3,.01),Chalk);
                    if(I%6==0 && FMath::Abs(P.X-10)>6) Cone(P-4.*N,Color);
                }
            }
            for(int I=-8;I<=8;++I) Cone(FVector(20*I,25*Side,0),Color);
            for(int I=-4;I<=4;++I) for(int Edge:{-1,1}) {
                Cone(FVector(50*I,Side*163+Edge*5,0),Color);
                Marks.Box(FVector(50*I,Side*163+Edge*4,.005),FRotator::ZeroRotator,FVector(.2,2,.01),Chalk);
            }
            for(int Edge:{-1,1}) {
                Cone(FVector(-153,Y+Edge*4,0),Color);
                Cone(FVector(-132,Y+Edge*4,0),Color);
                Marks.Box(FVector(-143,Y+Edge*4,.005),FRotator::ZeroRotator,FVector(20,.14,.01),Chalk);
            }
        }
        // The stripe segments follow the actual collision triangles up to
        // the lip. The long straight approach stays clear of both slaloms.
        for(int Side:{-1,1}) {
            const double Y=DirtGround::JumpY+Side*4.;
            for(int X=-60;X<=60;X+=30)Cone(FVector(X,Y,0),Orange);
            for(int X=-18;X<=DirtGround::LandingEnd;X+=2) {
                const double U=DirtGround::LipX+X;
                const double H=DirtGround::JumpHeight(U,Y);
                if(X%12==0 || X==-18)Cone(FVector(U,Y,H),Orange);
                if(X==DirtGround::LandingEnd)break;
                const double DZ=DirtGround::JumpHeight(U+2,Y)-H;
                Marks.Box(FVector(U+1,Y,H+.5*DZ+.015),FRotator(FMath::RadiansToDegrees(FMath::Atan2(DZ,2.)),0,0),
                    FVector(FMath::Sqrt(4.+DZ*DZ),.35,.02),X%4?Orange:Chalk);
            }
            for(int X=52;X<=72;X+=5)
                Marks.Box(FVector(X,Y-Side*2.9,.01),FRotator(0,-Side*34,0),FVector(4,.4,.015),Orange);
        }
        // A yellow dashed reference line follows the cambered surface.
        const FVector Bank(DirtGround::Bank.X,DirtGround::Bank.Y,0);
        for(int I=0;I<80;++I) {
            const double A=I*PI/40.;
            const FVector N(FMath::Cos(A),FMath::Sin(A),0);
            const double D=DirtGround::Radius;
            const FVector P=Bank+D*N+FVector(0,0,DirtGround::BankHeight(D)+.035);
            Marks.Box(P,FRotator(15.1,I*4.5,0),FVector(.29,1.92,.036),FColor(255,188,20));
            if(I%5==0) Cone(Bank+27.*N,FColor(255,188,20));
        }
        // Water is a thin non-colliding surface with a damp irregular rim.
        // The ground beneath still supplies all four suspension contacts.
        FRallyMesh Water;
        for(const auto& Pool:DirtGround::Pools) {
            const FVector C(Pool.X,Pool.Y,.013);
            const int Center=Water.Positions.Num();
            constexpr int Rings=42;
            Water.Vertex(C,Winter?FColor(60,116,161):FColor(43,63,73));
            for(int I=0;I<=144;++I) {
                const double A=I*PI/72.;
                const FVector Radial=FVector(Pool.RX*FMath::Cos(A),Pool.RY*FMath::Sin(A),0)*Pool.Edge(A);
                const int B=Water.Positions.Num();
                for(int J=1;J<=Rings;++J) {
                    const double T=J/40.;
                    const FVector P=C+T*Radial;
                    // Broken horizontal glints, soft tree shadows and a thin
                    // dark fringe of saturated soil at the waterline.
                    const double Ripple=FMath::Sin(7.6*P.X+1.4*FMath::Sin(2.1*P.Y)+.3*FMath::Sin(P.X*2.7));
                    const double Sky=.5+.5*FMath::Sin(.65*P.X+.54*FMath::Sin(P.Y*2.)+.44*Ripple);
                    const double Shine=FMath::Pow(FMath::Max(0.,Ripple),8.)*Sky;
                    const int Shade=FMath::RoundToInt((18.+31.*Sky+44.*Shine+5.*Ripple)*(1.-.5*FMath::SmoothStep(.66,1.,T)));
                    FColor Tint(Shade+4,Shade+18,Shade+25);
                    if(J==39) Tint=FColor(39,43,40);
                    if(J>=40) Tint=FColor(37+(J-40)*21,29+(J-40)*16,18+(J-40)*10);
                    if(Winter) {
                        const double Vein=FMath::Abs(FMath::Sin(1.2*P.Y+.34*P.X+.16*FMath::Sin(P.X*2.)+.04*Ripple));
                        const double Frost=FMath::SmoothStep(.74,1.04,T);
                        const int Ice=FMath::RoundToInt(40.+.55*Shade+87.*Frost+26.*(1.-FMath::SmoothStep(.01,.08,Vein)));
                        Tint=FColor(Ice,Ice+46,FMath::Min(255,Ice+78));
                    }
                    Water.Vertex(P,Tint);
                }
                if(I) {
                    Water.Triangle(Center,B,B-Rings);
                    for(int J=B;J<B+Rings-1;++J) {
                        Water.Triangle(J-Rings,J,J+1);
                        Water.Triangle(J-Rings,J+1,J+1-Rings);
                    }
                }
            }
        }
        Water.Install(Candidate,Paint,false);
        }
        auto* Fir=Instances(Candidate,TEXT("tree.fir"),true);
        auto* Spruce=Instances(Candidate,TEXT("tree.spruce"),true);
        for(int Side:{-1,1}) for(int Axis=0;Axis<2;++Axis) {
            const int Half=Axis?190:240;
            auto Edge=[&](double Along,double Out) {
                return Axis ? FVector(Side*(240+Out),Along,0) : FVector(Along,Side*(190+Out),0);
            };
            for(int I=-Half;I<Half;I+=10) {
                const FVector P=Edge(I,0);
                Marks.Box(P+FVector(0,0,.8),FRotator::ZeroRotator,FVector(.14,.14,1.6),Black);
                Marks.Box(P+FVector(0,0,1.55),FRotator::ZeroRotator,FVector(.18,.18,.32),Orange);
                Marks.Box(Edge(I+5,0)+FVector(0,0,1.13),FRotator(0,Axis*90,0),FVector(10,.05,.21),I%20?Chalk:Orange);
                for(int J=0;J<12;++J) {
                    const double Offset=Random.FRandRange(10,28);
                    const FVector Tree=Edge(I+Random.FRandRange(0,10),Offset);
                    auto* Group=J%3?Fir:Spruce;
                    const double Scale=Random.FRandRange(.85f,1.86f);
                    Group->AddInstance(FTransform(FRotator(0,Random.FRandRange(0,360),0),Tree*100.,FVector(Scale)));
                }
            }
        }
        Fir->RegisterComponent();
        Spruce->RegisterComponent();
        Marks.Install(Candidate,Paint,false);
        auto* Previous=DirtSite.Get();
        DirtSite=Candidate;
        bSurfaceSite=Lab;
        bWinterPad=Winter;
        if(IsValid(Previous))Previous->Destroy();
    }
    CancelBench();
    bControllerMenuOpen=bHistoryOpen=bTraceOpen=bSetupOpen=bOnCircuit=bReverse=false;
    CircuitDriver=ECarCircuitDriver::Human;
    ResetToTransform(FTransform(FRotator::ZeroRotator,DirtSite->GetActorLocation()+(Lab?FVector(-20000,SurfaceLab::Center(SurfaceLane)*100.,15):FVector(-16000,9500,15))),true);
    Movement()->SetHandbrakeInput(false);
    ApplyCameraView();
    EnableMenuInput();
}

void ACarPawn::RecoverRally()
{
    if(!OnRally())return;
    const auto World=ESplineCoordinateSpace::World;
    const float Key=RallyRoute->FindInputKeyClosestToWorldLocation(GetActorLocation());
    // The road follows the terrain between the more widely spaced spline
    // knots. Use its actual centre height to avoid spawning below a crest.
    FVector Local=RallyRoute->GetLocationAtSplineInputKey(Key,ESplineCoordinateSpace::Local);
    Local.Z=100.*Terrain(Local.X*.01,Local.Y*.01);
    const FVector P=RallyRoute->GetComponentTransform().TransformPosition(Local);
    const FRotator R=RallyRoute->GetDirectionAtSplineInputKey(Key,World).Rotation();
    const FTransform Grid=StartTransform;
    StartTransform=FTransform(R,P+FVector(0,0,20));
    ResetCar();
    StartTransform=Grid;
    ResetGhostAttempt(false);
}

void ACarLabGameMode::TickRallyTest(ACarPawn* C,float Delta)
{
    if(!WorkflowReference){
        WorkflowReference=MakeShared<FJsonObject>();
        if(FParse::Param(FCommandLine::Get(),TEXT("CornerTrace"))){
            C->bRaceHill=true;
            C->TireType=ECarTire::Dirt;
            C->DirtBalance=EDirtBalance::Sport;
            if(FParse::Param(FCommandLine::Get(),TEXT("StableTest"))){
                C->DirtBalance=EDirtBalance::Stable;
                C->DriverAids={ECarAssist::High,ECarAssist::High};
            }
        }
        C->MenuAction(TEXT("MenuRally"));
        if(!C->OnRally()){
            bWroteReport=true;WriteLabTest(TestName,WorkflowReference.ToSharedRef(),false);return;
        }
        C->SelectCircuitDriver(ECarCircuitDriver::Test);
        WorkflowReference->SetNumberField(TEXT("length_m"),C->CircuitRoute()->GetSplineLength()*.01);
        Elapsed=0;
        return;
    }
    #include "MiniSurvey.inl"
    #include "CornerTrace.inl"
    AITestMaxError=FMath::Max(AITestMaxError,C->CrossTrackErrorM);
    int32 Gravel=0,Dirt=0;
    for(int32 I=0;I<4;++I){
        const auto& W=C->Movement()->GetWheelState(I);
        if(!W.bInContact || !W.PhysMaterial.IsValid())continue;
        const FName Name=W.PhysMaterial->GetFName();
        if(Name==CarRoadSurface::Gravel())++Gravel;
        if(Name==CarRoadSurface::Soil())++Dirt;
    }
    if(Gravel==4)GravelTime+=Delta;
    if(Dirt==4)DirtTime+=Delta;
    if(!C->CompletedLaps && Elapsed<210.f)return;
    auto& Report=*WorkflowReference;
    Report.SetNumberField(TEXT("gravel_s"),GravelTime);
    Report.SetNumberField(TEXT("soil_s"),DirtTime);
    Report.SetNumberField(TEXT("max_error_m"),AITestMaxError);
    Report.SetNumberField(TEXT("lap_s"),C->LastLapTime);
    Report.SetNumberField(TEXT("progress"),C->TrackProgress);
    // The opening prints should still be there after the full lap and
    // long after the short-lived wheel decals have faded.
    const auto* Path=C->CircuitRoute();
    const auto Space=ESplineCoordinateSpace::World;
    const FVector Probe=Path->GetLocationAtDistanceAlongSpline(3000,Space)+80.*Path->GetRightVectorAtDistanceAlongSpline(3000,Space);
    const float Print=C->MiniRallyRoad ? C->MiniRallyRoad->PrintAt(Probe) : 0.f;
    Report.SetNumberField(TEXT("opening_print_after_lap"),Print);
    const bool Completed=C->CompletedLaps==1 && GravelTime>20 && DirtTime>8 && AITestMaxError<5 && Print>.1f;
    const uint32 Hash=C->Ghost.Course;
    C->SelectCircuitDriver(ECarCircuitDriver::Human);
    C->RecoverRally();
    const bool Rejoined=C->OnRally() && !C->Ghost.Armed && C->CompletedLaps==1;
    C->MenuAction(TEXT("MenuCircuit"));
    const bool Restored=C->bOnCircuit && !C->OnRally() && C->CircuitRoute()==C->LabTrack->Route &&
        Hash!=0 && !C->Ghost.Course && C->CompletedLaps==0;
    Report.SetBoolField(TEXT("rejoined"),Rejoined);
    Report.SetBoolField(TEXT("paved_circuit_restored"),Restored);
    bWroteReport=true;
    WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Completed && Rejoined && Restored);
}
