#include "CarLab.h"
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

namespace
{
// Course design in metres. Both the forest floor and road follow this relief.
double Terrain(double X,double Y)
{
    const double Rise=2.8*FMath::Sin(.026*X)*FMath::Cos(.019*Y)+2.0*FMath::Sin(.035*Y)
                    + .65*FMath::Sin(.058*X+.044*Y);
    return Rise*FMath::SmoothStep(6.,48.,FMath::Sqrt(X*X+Y*Y)); // level start box
}

struct FRallyMesh
{
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<int32> Indices;

    void Vertex(FVector P,FColor Color)
    {
        Positions.Add(P*100.);
        UV.Emplace(P.X*.25,P.Y*.25);
        Colors.Add(Color);
        Normals.Add(FVector::ZeroVector);
    }

    void Triangle(int32 A,int32 B,int32 C)
    {
        Indices.Append({A,B,C});
        const FVector N=FVector::CrossProduct(Positions[C]-Positions[A],Positions[B]-Positions[A]);
        Normals[A]+=N; Normals[B]+=N; Normals[C]+=N;
    }

    void Connect(int32 Width)
    {
        const int32 Start=Positions.Num()-2*Width;
        if(Start<0)return;
        for(int32 I=Start;I<Start+Width-1;++I){
            Triangle(I,I+1,I+Width);
            Triangle(I+Width,I+1,I+Width+1);
        }
    }

    // One vertex-coloured mesh for the gate, verge posts and direction boards.
    void Box(FVector Center,FRotator Rotation,FVector Size,FColor Color)
    {
        const int32 Start=Positions.Num();
        for(int32 I=0;I<8;++I){
            const FVector Corner(I&1?.5:-.5,I&2?.5:-.5,I&4?.5:-.5);
            Vertex(Center+Rotation.RotateVector(Corner*Size),Color);
        }
        const int32 Faces[][4]={{0,2,6,4},{1,5,7,3},{0,4,5,1},{2,3,7,6},{0,1,3,2},{4,6,7,5}};
        for(const auto& Face:Faces){
            Triangle(Start+Face[0],Start+Face[1],Start+Face[2]);
            Triangle(Start+Face[0],Start+Face[2],Start+Face[3]);
        }
    }

    void Install(AActor* Owner,UMaterialInterface* Material,bool Collision=true,UPhysicalMaterial* Surface=nullptr)
    {
        for(auto& N:Normals)N.Normalize();
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
        Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetCollisionProfileName(Collision ? TEXT("BlockAll") : TEXT("NoCollision"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetMaterial(0,Material);
        Mesh->SetPhysMaterialOverride(Surface ? Surface : Material->GetPhysicalMaterial());
        Mesh->CreateMeshSection(0,Positions,Indices,Normals,UV,Colors,{},Collision);
        Mesh->RegisterComponent();
    }
};

UInstancedStaticMeshComponent* Instances(AActor* Owner,const TCHAR* Name,bool Forest=false)
{
    const FString Path=FString::Printf(TEXT("/Game/VehicleLab/HillClimb/SM_%s.SM_%s"),Name,Name);
    auto* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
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

void DressCourse(AActor* Owner,USplineComponent* Path)
{
    FRandomStream Seed(381);
    auto* Fir=Instances(Owner,TEXT("Tree1"),true);
    auto* Spruce=Instances(Owner,TEXT("Tree0"),true);
    auto* Birch=Instances(Owner,TEXT("Tree2"),true);
    auto* Grass=Instances(Owner,TEXT("WoodlandGrass"));
    auto* Rock=Instances(Owner,TEXT("Granite"));
    Grass->SetCullDistances(5500,8500);
    Rock->SetCullDistances(8000,13000);
    const auto Local=ESplineCoordinateSpace::Local;
    auto Place=[&](UInstancedStaticMeshComponent* Group,FVector P,float Scale){
        P.Z=Terrain(P.X,P.Y)-.33;
        Group->AddInstance(FTransform(FRotator(0,Seed.FRandRange(0,360),0),P*100.,FVector(Scale)));
    };
    // Reject trees near any leg of the loop, including the inside of hairpins.
    for(int32 I=0;I<4900;++I){
        FVector P(Seed.FRandRange(-165,295),Seed.FRandRange(-95,275),0);
        const FVector World=Path->GetComponentTransform().TransformPosition(100.*P);
        const FVector Nearest=Path->FindLocationClosestToWorldLocation(World,ESplineCoordinateSpace::World);
        const float Clearing=950.f+220.f*FMath::Sin(P.X*.07+P.Y*.05);
        if(FVector::Dist2D(World,Nearest)<Clearing)continue;
        Place(I%6==0 ? Birch : I%2 ? Fir : Spruce,P,Seed.FRandRange(.58f,1.33f));
    }

    FRallyMesh Signs;
    const FColor Orange(255,83,12),White(248,246,235),Black(26,30,31);
    // Short runs of sagging safety tape along the start and outside of bends.
    auto TapePoint=[&](float D,int Side){
        const FVector Center=Path->GetLocationAtDistanceAlongSpline(D,Local)*.01;
        const FVector Forward=Path->GetDirectionAtDistanceAlongSpline(D,Local);
        FVector Post=Center+FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal()*Side*5.72;
        Post.Z=Terrain(Post.X,Post.Y)+.74;
        return Post;
    };
    for(const FVector2D Zone : {FVector2D(5,1),FVector2D(5,-1),FVector2D(101,-1),
        FVector2D(227,-1),FVector2D(368,1),FVector2D(479,-1),FVector2D(692,-1),FVector2D(850,-1)}){
        FVector Prev;
        for(int I=0;I<=60;++I){
            FVector P=TapePoint(100*Zone.X+60*I,int(Zone.Y));
            P.Z-=.12*FMath::Sin((I%6)*PI/6.);
            if(I%6==0){
                Signs.Box(P-FVector(0,0,.41),FRotator::ZeroRotator,FVector(.066,.066,1.22),Black);
                Signs.Box(P+FVector(0,0,.17),FRotator::ZeroRotator,FVector(.078,.078,.1),Orange);
            }
            if(I) Signs.Box((P+Prev)*.5,(P-Prev).Rotation(),FVector((P-Prev).Size()+.01,.018,.10),
                I%2 ? FColor(235,23,4) : White);
            Prev=P;
        }
    }
    auto* Chips=Instances(Owner,TEXT("GravelChips"));
    Chips->SetCullDistances(2800,5200);
    for(float D=0;D<Path->GetSplineLength();D+=100.f){
        const FVector P=Path->GetLocationAtDistanceAlongSpline(D,Local)*.01;
        const FRotator Yaw(0,Path->GetDirectionAtDistanceAlongSpline(D,Local).Rotation().Yaw,0);
        for(int Side:{-1,1}){
            const FVector Out=Yaw.RotateVector(FVector(0,Side,0));
            const float Patch=.5f+.5f*FMath::Sin(D*.0034f+Side*2.f);
            for(int I=0;I<3+int(8*Patch);++I){
                const FVector Scatter=Yaw.Vector()*Seed.FRandRange(-1.4f,1.4f);
                Place(Grass,P+Scatter+Out*Seed.FRandRange(5.8f,10.f),Seed.FRandRange(.55f,1.1f+Patch));
            }
            FVector Chip=P+Out*Seed.FRandRange(3.9f,5.2f);
            Chip.Z=Terrain(Chip.X,Chip.Y)-.035;
            Chips->AddInstance(FTransform(Yaw,Chip*100.,FVector(Seed.FRandRange(.6f,1.4f))));
            if(Seed.FRand()<.065f){
                const FVector Bank=P+Out*Seed.FRandRange(7.9f,10.f);
                for(int32 J=0;J<6;++J)
                    Place(Rock,Bank+Yaw.Vector()*Seed.FRandRange(-3,3)+Out*Seed.FRandRange(-.6f,1.7f),
                        Seed.FRandRange(.36f,J<2 ? 1.45f : .85f));
            }
            if(int32(D)%1200==0 && D>600 && D<Path->GetSplineLength()-600){
                FVector Base=P+Out*5.25;
                Base.Z=Terrain(Base.X,Base.Y)-.18;
                Signs.Box(Base+FVector(0,0,.55),Yaw,FVector(.10,.14,1.10),White);
                Signs.Box(Base+FVector(0,0,1.),Yaw,FVector(.11,.15,.23),Orange);
                const auto Entry=Path->GetDirectionAtDistanceAlongSpline(D-600,Local);
                const auto Exit=Path->GetDirectionAtDistanceAlongSpline(D+600,Local);
                if(Side*FVector::CrossProduct(Entry,Exit).Z<-.35){
                    const FRotator Face(0,Yaw.Yaw+Side*24,0);
                    Signs.Box(Base+FVector(0,0,1.54),Face,FVector(.08,1.18,.95),Black);
                    for(int Half:{-1,1}){
                        const FRotator Arrow(0,Face.Yaw,-Side*Half*36);
                        Signs.Box(Base+Face.RotateVector(FVector(-.06,0,1.54+Half*.16)),
                            Arrow,FVector(.05,.68,.16),Orange);
                    }
                }
            }
        }
    }
    for(auto* Group:{Fir,Spruce,Birch,Grass,Rock,Chips}){
        Group->RegisterComponent();
        if(auto* Trees=Cast<UHierarchicalInstancedStaticMeshComponent>(Group))
            Trees->BuildTreeIfOutdated(false,false);
    }
    // Checkered gantry marks the timing line from either direction.
    for(int Side:{-1,1}){
        Signs.Box(FVector(0,Side*5.3,2),FRotator::ZeroRotator,FVector(.25,.25,4.6),Black);
        Signs.Box(FVector(0,Side*5.3,1.1),FRotator::ZeroRotator,FVector(.27,.27,2.2),Orange);
    }
    for(int Row=0;Row<2;++Row)for(int Col=0;Col<24;++Col)
        Signs.Box(FVector(0,(Col-11.5)*.45,4.3+.45*Row),FRotator::ZeroRotator,
            FVector(.23,.45,.45),(Col+Row)%2 ? White : Black);
    if(auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color")))
        Signs.Install(Owner,Paint,false);
}
}

USplineComponent* ACarPawn::BuildRallyCourse()
{
    auto* Gravel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Gravel.M_Gravel"));
    auto* Earth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Highlands.M_Highlands"));
    auto* Soil=LoadObject<UPhysicalMaterial>(nullptr,TEXT("/Game/VehicleLab/HillClimb/PM_OffRoad.PM_OffRoad"));
    if(!Gravel || !Earth || !Soil)return nullptr;
    auto* Site=GetWorld()->SpawnActor<AActor>();
    if(!Site)return nullptr;
    auto* Path=NewObject<USplineComponent>(Site);
    Site->SetRootComponent(Path);
    Path->SetMobility(EComponentMobility::Static);
    Path->SetWorldLocation(FVector(-200000,0,2000));
    Path->SetDrawDebug(false);
    Path->ClearSplinePoints(false);
    const FVector2D Points[]={
        {0,0},{55,0},{106,0},{139,14},{166,44},{197,50},{222,71},
        {219,105},{192,119},{162,108},{138,85},{107,80},{86,98},
        {89,128},{111,155},{101,182},{69,189},{25,172},{-15,165},
        {-48,145},{-49,113},{-24,92},{-24,67},{-55,50},{-65,25},{-45,3}
    };
    for(const auto& P:Points)
        Path->AddSplinePoint(100.*FVector(P.X,P.Y,Terrain(P.X,P.Y)),ESplineCoordinateSpace::Local,false);
    Path->SetClosedLoop(true);
    Path->RegisterComponent();

    FRallyMesh Floor;
    for(int X=-240;X<=370;X+=2){
        for(int Y=-170;Y<=350;Y+=2)
            Floor.Vertex(FVector(X,Y,Terrain(X,Y)-.32),FColor::White);
        Floor.Connect(261);
    }
    Floor.Install(Site,Earth);

    // Preserve the gravel grain on the darker soil but use its own contact
    // material. All wheel traces hit the same mesh the driver sees.
    auto* Dirt=UMaterialInstanceDynamic::Create(Gravel,Site);
    Dirt->PhysMaterial=Soil;
    Dirt->bOverridePhysMaterial=true;
    const float Length=Path->GetSplineLength();
    const int32 Steps=FMath::CeilToInt(Length/40.f);
    const double Offsets[]={-6.6,-5.4,-4.5,-3,-1.5,-.85,-.4,0,.4,.85,1.5,3,4.5,5.4,6.6};
    FRallyMesh Wear[2];
    FRandomStream Grain(217);
    const int32 Ends[]={0,Steps*34/100,Steps*60/100,Steps};
    for(int Section=0;Section<3;++Section){
        FRallyMesh Road;
        const bool Soft=Section==1;
        for(int I=Ends[Section];I<=Ends[Section+1];++I){
            const float D=I==Steps ? 0.f : Length*I/Steps;
            const FVector P=.01*Path->GetLocationAtDistanceAlongSpline(D,ESplineCoordinateSpace::Local);
            const FVector Right=FVector::CrossProduct(FVector::UpVector,
                Path->GetDirectionAtDistanceAlongSpline(D,ESplineCoordinateSpace::Local)).GetSafeNormal();
            const double M=D*.01;
            const double Ripples=FMath::SmoothStep(40.,47.,M)*(1.-FMath::SmoothStep(78.,86.,M));
            for(double Offset:Offsets){
                FVector V=P+Offset*Right;
                const double A=FMath::Abs(Offset);
                const double Rut=FMath::Exp(-FMath::Square((A-.85)/.42));
                const double Shoulder=FMath::SmoothStep(4.35,6.6,A);
                const double Bumps=.021*Ripples*FMath::Sin(M*2.2+Offset*.45)+
                    .009*FMath::Sin(V.X*1.31+V.Y*.87)*FMath::Sin(V.Y*1.44);
                V.Z=Terrain(V.X,V.Y)+FMath::Lerp(Bumps-.019*Rut-.002*A*A,-.38,Shoulder);
                const double Tone=1.-.38*Rut-.18*Shoulder+.045*FMath::Sin(V.X+V.Y);
                const FLinearColor Tint=Soft ? FLinearColor(.54f,.36f,.24f) : FLinearColor(.69f,.72f,.97f);
                Road.Vertex(V,(Tint*float(Tone)).ToFColor(false));
            }
            Road.Connect(UE_ARRAY_COUNT(Offsets));
            // Lay irregular strips of compacted grit on the two rut profiles.
            // Interpolate the exact shoulder heights without adding collision.
            for(int Side:{-1,1}){
                const int32 Mid=Road.Positions.Num()-8+Side*2;
                const FVector Rut=Road.Positions[Mid]*.01;
                auto& Strip=Wear[Side>0];
                const float Drift=.12f*FMath::Sin(M*.17)+.04f*FMath::Sin(M*.74);
                const float Width=.15f+.06f*FMath::Sin(M*.43+Side)+Grain.FRandRange(-.065f,.065f);
                const float Shade=.92f+.08f*FMath::Sin(M*.57+Side);
                for(int J=-4;J<=4;++J){
                    const float A=Drift+Width*J*.25f;
                    const FVector Edge=Road.Positions[Mid+(A>0?1:-1)]*.01;
                    const FVector Contact=FMath::Lerp(Rut,Edge,FMath::Abs(A)/FVector::Dist2D(Edge,Rut));
                    const float Value=Grain.FRandRange(.53f,1.15f)*Shade*(.72f+.28f*FMath::Square(J*.25f));
                    const FLinearColor Rock=Soft ? FLinearColor(.15f,.09f,.037f) : FLinearColor(.27f,.20f,.104f);
                    Strip.Vertex(Contact+FVector(0,0,.006),(Rock*Value).ToFColor(true));
                }
                if (I>Ends[Section] && FMath::Sin(.75*M+Side)+Grain.FRandRange(0.f,.6f)>-.81f) Strip.Connect(9);
            }
        }
        Road.Install(Site,Soft ? Dirt : Gravel);
    }
    if(auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color")))
        for(auto& Strip:Wear)Strip.Install(Site,Paint,false);
    DressCourse(Site,Path);
    for(float D:{8700.f,11100.f,25200.f,31000.f,50500.f,69100.f,82600.f}) {
        const auto Local=ESplineCoordinateSpace::Local;
        const FVector P=Path->GetLocationAtDistanceAlongSpline(D,Local);
        const FVector Right=Path->GetRightVectorAtDistanceAlongSpline(D,Local);
        for(int Side:{-1,1}) {
            FVector Base=P+Side*420.*Right;
            Base.Z=Terrain(Base.X*.01,Base.Y*.01)*100.;
            UCarCone::Place(Site,Path->GetComponentTransform().TransformPosition(Base),FColor(255,66,8));
        }
    }
    return Path;
}

void ACarPawn::JumpStart()
{
    if(!bDirtPad || !DirtSite)return;
    const FTransform Grid=StartTransform;
    StartTransform=FTransform(FRotator::ZeroRotator,DirtSite->GetActorLocation()+FVector(-6000,DirtGround::JumpY*100.,15));
    ResetCar();
    StartTransform=Grid;
    Movement()->SetHandbrakeInput(false);
}

void ACarPawn::StartDirtPad(bool Winter)
{
    if (Tour.Active || Study.Active() || SpringComparison.Active) return;
    if(DirtSite && Winter!=bWinterPad) {
        DirtSite->Destroy();
        DirtSite=nullptr;
    }
    if (!DirtSite) {
        auto* Gravel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Gravel.M_Gravel"));
        auto* Soil=LoadObject<UPhysicalMaterial>(nullptr,TEXT("/Game/VehicleLab/HillClimb/PM_OffRoad.PM_OffRoad"));
        auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Color.M_Color"));
        if (!Gravel || !Soil || !Paint) { GarageMessage=TEXT("Dirt pad materials unavailable."); return; }
        DirtSite=GetWorld()->SpawnActor<AActor>();
        if (!DirtSite) return;
        auto* Root=NewObject<USceneComponent>(DirtSite);
        DirtSite->SetRootComponent(Root);
        Root->SetMobility(EComponentMobility::Static);
        bWinterPad=Winter;
        Root->SetWorldLocation(DirtGround::Origin+FVector(0,0,Winter?DirtGround::SnowCm:0.));
        Root->RegisterComponent();
        auto* Clay=UMaterialInstanceDynamic::Create(Gravel,DirtSite);
        Clay->PhysMaterial=Soil;
        Clay->bOverridePhysMaterial=true;

        FRandomStream Random(273);
        FRallyMesh Marks;
        const FColor Chalk=Winter ? FColor(31,75,109) : FColor(236,221,168);
        const FColor Orange(255,66,8),Black(20,24,25);
        auto Cone=[&](FVector P,FColor Color) {
            UCarCone::Place(DirtSite,Root->GetComponentLocation()+P*100.,Color);
        };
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
            Ground.Install(DirtSite,Finish,true,Base->GetPhysicalMaterial());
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
                Ruts.Install(DirtSite,Finish,false);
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
        Water.Install(DirtSite,Paint,false);
        auto* Fir=Instances(DirtSite,TEXT("Tree1"),true);
        auto* Spruce=Instances(DirtSite,TEXT("Tree0"),true);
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
                    FVector Tree=Edge(I+Random.FRandRange(0,10),Random.FRandRange(10,28));
                    auto* Group=J%3?Fir:Spruce;
                    Group->AddInstance(FTransform(FRotator(0,Random.FRandRange(0,360),0),Tree*100.,FVector(Random.FRandRange(.85f,1.86f))));
                }
            }
        }
        Fir->RegisterComponent();
        Spruce->RegisterComponent();
        Marks.Install(DirtSite,Paint,false);
    }
    CancelBench();
    bControllerMenuOpen=bHistoryOpen=bTraceOpen=bSetupOpen=bOnCircuit=bReverse=false;
    CircuitDriver=ECarCircuitDriver::Human;
    ResetToTransform(FTransform(FRotator::ZeroRotator,DirtSite->GetActorLocation()+FVector(-16000,9500,15)),true);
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
        C->MenuAction(TEXT("MenuRally"));
        if(!C->OnRally()){
            bWroteReport=true;WriteLabTest(TestName,WorkflowReference.ToSharedRef(),false);return;
        }
        C->SelectCircuitDriver(ECarCircuitDriver::Test);
        WorkflowReference->SetNumberField(TEXT("length_m"),C->CircuitRoute()->GetSplineLength()*.01);
        Elapsed=0;
        return;
    }
    AITestMaxError=FMath::Max(AITestMaxError,C->CrossTrackErrorM);
    int32 Gravel=0,Dirt=0;
    for(int32 I=0;I<4;++I){
        const auto& W=C->Movement()->GetWheelState(I);
        if(!W.bInContact || !W.PhysMaterial.IsValid())continue;
        const FName Name=W.PhysMaterial->GetFName();
        if(Name==TEXT("PM_LooseGravel"))++Gravel;
        if(Name==TEXT("PM_OffRoad"))++Dirt;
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
    const bool Completed=C->CompletedLaps==1 && GravelTime>20 && DirtTime>8 && AITestMaxError<5;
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
