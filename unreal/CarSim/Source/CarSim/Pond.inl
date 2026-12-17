// Included inside CarRallyStage after the MRS1 reader. All lengths below in metres.
namespace Pond
{
struct FLook
{
    UMaterialInterface *Track=nullptr,*Bank=nullptr,*Sprays=nullptr,*Wood=nullptr;
    TMap<FIntPoint,TArray<int32>> Grid;
    static FIntPoint Cell(const FVector& P) {
        return FIntPoint(FMath::FloorToInt(P.X/32.),FMath::FloorToInt(P.Y/32.));
    }
    FString Tag;
    UMaterialInterface* Mat(const FString& Kind)const{
        const FString Name=TEXT("M_")+Tag+Kind;
        return LoadObject<UMaterialInterface>(nullptr,*(TEXT("/Game/Pond/")+Name+TEXT(".")+Name));
    }
    void Crown(UInstancedStaticMeshComponent* Group)const{
        for(int I=0;I<Group->GetNumMaterials();++I){
            auto* Original=Group->GetMaterial(I);
            if(!Original)continue;
            const FString Name=Original->GetName();
            if(Name==TEXT("M_Boughs") || Name==TEXT("M_Canopy")){
                if(auto* Green=Mat(Name==TEXT("M_Boughs")?TEXT("Fir"):TEXT("Hardwood")))Group->SetMaterial(I,Green);
            }
        }
    }
    bool Init(const FPack& Pack){
        if(Pack.Key==TEXT("nefr-2021-morton-cutoff/forward"))Tag=TEXT("Morton");
        else if(Pack.Key==TEXT("mini-loop"))Tag=TEXT("Loop");
        else if(Pack.Key!=TEXT("nefr-2021-shag-pond/forward"))return false;
        if(FParse::Param(FCommandLine::Get(),Tag.IsEmpty()?TEXT("OriginalPond"):TEXT("OriginalForest")))return false;
        Track=Mat(TEXT("Track")); Bank=Mat(TEXT("Bank")); Sprays=Mat(TEXT("Sprays")); Wood=Mat(TEXT("Wood"));
        if (!Track || !Bank || !Sprays || !Wood) return false;
        for (int I=8;I+8<Pack.Gravel.Num();I+=17) Grid.FindOrAdd(Cell(FVector(Pack.Gravel[I]))).Add(I);
        UE_LOG(LogTemp,Display,TEXT("Pond forest active"));
        return true;
    }
    // Signed distance to the road shoulder. Project onto the nearest segment to avoid
    // a scalloped gravel apron between the one-metre samples.
    double Margin(const FPack& Pack,const FVector& P) const {
        auto C=Cell(P);
        double Best=32.*32.;
        int J=-1;
        for(int X=-1;X<=1;++X) for(int Y=-1;Y<=1;++Y)
            if(auto* Rows=Grid.Find(C+FIntPoint(X,Y))) for(int I:*Rows) {
                const double D=FVector::DistSquared2D(P,FVector(Pack.Gravel[I]));
                if(D<Best){Best=D;J=I;}
            }
        if(J<0)return 50.;
        const FVector A(Pack.Gravel[J]);
        for(int K:{J-17,J+17}) if(Pack.Gravel.IsValidIndex(K)){
            const FVector V=FVector(Pack.Gravel[K])-A;
            double T=FMath::Clamp(((P.X-A.X)*V.X+(P.Y-A.Y)*V.Y)/FMath::Max(1.e-6,V.SizeSquared2D()),0.,1.);
            Best=FMath::Min(Best,FVector::DistSquared2D(P,A+V*T));
        }
        return FMath::Sqrt(Best)-FVector::Dist2D(A,FVector(Pack.Gravel[J-8]));
    }
    static FColor Soil(const FVector& P,double D) {
        double M=.49+.27*sin(.41*P.X+.29*P.Y)+.19*cos(P.Y*1.37-P.X*.42);
        return FLinearColor(1.-FMath::SmoothStep(-.12,1.02+M,D),M,.46+.28*cos(P.X*.74+P.Y*.92)).ToFColor(false);
    }
    static void Surfacing(FRallyMesh& Road,const FPack& Pack,int I) {
        const int J=I-I%17+8;
        const double S=(I/17-Pack.Start)*Pack.Length/(Pack.Finish-Pack.Start);
        const double D=FVector3f::Dist2D(Pack.Gravel[J],Pack.Gravel[I])*(I<J?-1.:1.);
        const double Edge=FMath::Abs(I%17-8)/8.;
        const double Line=.24*sin(S/16.)+.145*cos(S/7.)+.06*sin(S*.51);
        const double Path=FMath::Exp(-FMath::Square((FMath::Abs(D-Line)-.81)/(.42+.09*sin(S*.18))));
        const double EdgeWear=FMath::Pow(Edge,4.);
        const double Variation=.064*sin(.82*S+2.*D)+.075*cos(.21*S-D)+.06*sin(S*1.37+D*7.);
        Road.Colors.Last()=FLinearColor(.76-(.35+.086*sin(S*.28+D)) * Path-.185*EdgeWear+Variation,
            .35+.48*EdgeWear-.28*Path+Variation,.79*EdgeWear).ToFColor(false);
        Road.UV.Last()=FVector2D(S*.5,D*.5);
    }
};

struct FClump
{
    FRallyMesh Leaf,Timber;
    void Card(FVector P,double Yaw,double W,FVector Rise,int Tile,FLinearColor Hue) {
        FVector U(cos(Yaw)*W*.5,sin(Yaw)*W*.5,0.);
        const double X=.5*(Tile%2), Y=.5*(Tile/2);
        const int B=Leaf.Positions.Num();
        const FVector N=FVector(-.24*sin(Yaw),.24*cos(Yaw),1.).GetSafeNormal();
        for (int J=0;J<4;J++){
            Leaf.Vertex(P+((J&1)?U:-U)+((J&2)?Rise:FVector::ZeroVector),
                        (Hue*((J&2)?1.f:.39f)).ToFColor(false));
            Leaf.Normals.Last()=N;
            Leaf.UV.Last()=FVector2D(X+((J&1)?.497:.003),Y+((J&2)?.003:.497));
        }
        Leaf.Indices.Append({B,B+2,B+1,B+1,B+2,B+3});
    }
    void Stone(FVector P, double Radius, double Height, double Yaw, FLinearColor Color) {
        // Embed a broken ring and an off-centre crown in the gravel plane.
        const int Start=Timber.Positions.Num();
        const FVector U(cos(Yaw),sin(Yaw),0.),V(-U.Y,U.X,0.);
        Timber.Vertex(P+U*.17*Radius+FVector(0,0,Height),Color.ToFColor(false));
        for(int J=0;J<6;J++){
            double T=J*PI/3.;
            FVector R=(U*cos(T)+V*(.73*sin(T)))*Radius;
            Timber.Vertex(P+R*(.66+.12*cos(J*2.3))+FVector(0,0,Height*(.5+.21*sin(J*5.2))),(Color*.84f).ToFColor(false));
            Timber.Vertex(P+R-FVector(0,0,Radius*.43),(Color*.48f).ToFColor(false));
        }
        for(int J=0;J<6;J++){
            int A=Start+1+J*2, B=Start+1+((J+1)%6)*2;
            Timber.Triangle(Start,B,A);
            Timber.Triangle(A,B,A+1);
            Timber.Triangle(B,B+1,A+1);
        }
    }
    void Stem(FVector P,FVector Axis,double Radius,double Tip,FLinearColor Hue) {
        const FVector K=Axis.GetSafeNormal();
        FVector A,B;
        K.FindBestAxisVectors(A,B);
        const int S=Timber.Positions.Num();
        for(int I=0;I<=7;I++){
            double T=I*2.*PI/7.;
            FVector V=A*cos(T)+B*sin(T);
            for(int J=0;J<2;J++){
                Timber.Vertex(P+Axis*J+V*(J?Tip:Radius),Hue.ToFColor(false));
                Timber.UV.Last()=FVector2D(I/7.,J*Axis.Size()*.34);
            }
            if(I){
                int L=S+2*I;
                Timber.Triangle(L-2,L-1,L);
                Timber.Triangle(L,L-1,L+1);
            }
        }
    }
    void Publish(AActor& Course,const FLook& Look,int Range){
        if(Leaf.Indices.Num()){
            auto* Plants=Leaf.Install(&Course,Look.Sprays,false);
            Plants->SetCullDistance(Range);
            Plants->SetCastShadow(true);
            // Both materials in this clump share bounds, culling and collision.
            if(Timber.Indices.Num()){
                for(auto& N:Timber.Normals)N.Normalize();
                Plants->SetMaterial(1,Look.Wood);
                Plants->CreateMeshSection(1,Timber.Positions,Timber.Indices,Timber.Normals,
                    Timber.UV,Timber.Colors,{},false);
            }
        }
        else if(Timber.Indices.Num()){
            auto* Trunks=Timber.Install(&Course,Look.Wood,false);
            Trunks->SetCullDistance(Range);
        }
    }
};

static void Meadow(AActor& Course,const FPack& Pack,const FLook& Look,const TArray<float>& Margins)
{
    TArray<FTransform> Near[7];
    FRandomStream Plants(294782);
    FRandomStream Rand(86322);
    auto R=[&](){return double(Rand.FRand());};
    TMap<FIntPoint,FClump> Blocks;
    auto At=[&](FVector P)->FClump&{return Blocks.FindOrAdd(FLook::Cell(P));};
    // Index each exclusion disk in every 32 m cell it touches. Prop poses
    // use centimetres, while the procedural geometry and cell keys use metres.
    TMap<FIntPoint,TArray<FVector>> Exclusions;
    for(const auto& Prop:Pack.Props){
        const FVector Center=Prop.Pose.GetLocation();
        const auto Lo=FLook::Cell((Center-FVector(160.,160.,0.))*.01);
        const auto Hi=FLook::Cell((Center+FVector(160.,160.,0.))*.01);
        for(int X=Lo.X;X<=Hi.X;++X)for(int Y=Lo.Y;Y<=Hi.Y;++Y)
            Exclusions.FindOrAdd(FIntPoint(X,Y)).Add(Center);
    }
    // Scatter on actual triangles so plants follow cut banks, ditches and rises.
    for(int I=0;I<Pack.Faces.Num();I+=3){
        int A=Pack.Faces[I],B=Pack.Faces[I+1],C=Pack.Faces[I+2];
        if(FMath::Min3(Margins[A],Margins[B],Margins[C])>13.f)continue;
        const FVector P(Pack.Terrain[A]),U=FVector(Pack.Terrain[B])-P,V=FVector(Pack.Terrain[C])-P;
        double Area=.5*FMath::Abs(U.X*V.Y-U.Y*V.X);
        int Attempts=FMath::Min(150,FMath::FloorToInt(Area*(Look.Tag==TEXT("Morton")?3.55:5.5)+R()));
        for(int J=0;J<Attempts;J++){
            double X=R();
            double Y=R();
            if(X+Y>1){X=1-X;Y=1-Y;}
            FVector Base=P+X*U+Y*V;
            double D=Margins[A]*(1-X-Y)+Margins[B]*X+Margins[C]*Y;
            if(D<-.14||D>12.|| (D>4.&&R()>.13))continue;
            double Patch=.49+.21*sin(Base.X*.91+Base.Y*.63)+.19*cos(Base.Y*1.65-Base.X*.51)+.11*sin(Base.Y*4.13);
            if(D<.37-.46*Patch || R()>Patch+.27)continue;
            if(const auto* Nearby=Exclusions.Find(FLook::Cell(Base))){
                if(Nearby->ContainsByPredicate([&](const FVector& Center){
                    return FVector::DistSquared2D(Base*100.,Center)<FMath::Square(160.);}))continue;
            }
            auto& Block=At(Base);
            const double Stand=.5+.26*sin(Base.X*.183-Base.Y*.269)+.24*cos(Base.Y*.32+Base.X*.091);
            const double Verge=D+.91*Stand+.38*sin(Base.X*.91+Base.Y*.57);
            int Kind=Verge>1.64 && R()<.031+.21*Stand*Stand ? 1 : (D>.45 && R()<.21 ? 2 : 0);
            double H=(.12+R()*.48)*(.58+Patch)*FMath::Clamp(D*1.7,.3,1.);
            if(Kind==1) H*=1.35+1.74*Stand;
            double Yaw=R()*PI;
            FLinearColor Hue=FMath::Lerp(FLinearColor(.069f,.126f,.028f),FLinearColor(.27f,.30f,.066f),float(R()*.7+.3*Patch));
            if(Kind==1) Hue=FLinearColor(.062f,.099f,.038f)*float(.43+R());
            if(Kind==0 && (D<.09+.52*Stand||Patch<.34))Hue=FLinearColor(.34f,.285f,.154f)*float(.43+.67*R());
            // Replace a subset of the old flat clumps inside the verge only.
            // Separate random stream keeps the gravel and remaining plants in place.
            const bool Fern=Kind==2 && D>.54 && D<3.6 && Plants.FRand()<.64f;
            const bool Pine=Kind==1 && D>1.42 && D<6.8 && Plants.FRand()<.39f;
            if(Fern || Pine){
                const int Slot=Pine?Plants.RandRange(4,6):Plants.RandRange(0,3);
                const double Size=Pine?Plants.FRandRange(.88f,2.58f):Plants.FRandRange(.78f,1.64f);
                const FVector Scale(Size,Size,Size*Plants.FRandRange(.86f,1.16f));
                const double PlantYaw=Plants.FRandRange(0.f,360.f);
                Near[Slot].Emplace(FRotator(Plants.FRandRange(-5.f,5.f),PlantYaw,0.),
                                   Base*100.-FVector(0,0,1.7),Scale);
            }
            for(int L=0;L<3;++L){
                double T=Yaw+L*PI/3.;
                const double Width=H*(1.18+.72*R());
                if(!Fern && !Pine)Block.Card(Base-FVector(0,0,.035),T,Width,FVector(-sin(T)*.16,cos(T)*.16,1.)*H,Kind,Hue);
            }
            if(D>.85 && R()<.035){
                const double Draw=R();
                double Radius=.072+Draw*R()*.36;
                Block.Stone(Base,Radius,Radius*(.24+.51*R()),Yaw,FLinearColor(.135f,.132f,.114f));
            }
            if(D>1.4 && R()<.013)
                Block.Stem(Base,FVector(cos(Yaw)*1.4,sin(Yaw)*1.4,.06),.059,.021,FLinearColor(.12f,.079f,.043f));
        }
    }
    for(int Slot=0;Slot<7;++Slot){
        if(Near[Slot].IsEmpty())continue;
        const FString Asset=FString::Printf(TEXT("/Game/Pond/SM_%s%d"),Slot<4?TEXT("Fern"):TEXT("Pine"),Slot<4?Slot:Slot-4);
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*(Asset+TEXT(".")+FPaths::GetCleanFilename(Asset)));
        if(!Mesh)continue;
        auto* Batch=NewObject<UHierarchicalInstancedStaticMeshComponent>(&Course);
        Batch->SetupAttachment(Course.GetRootComponent());
        Batch->SetStaticMesh(Mesh);
        if(!Look.Tag.IsEmpty()){
            if(auto* Mat=Look.Mat(Slot<4?TEXT("Frond"):TEXT("Bark")))Batch->SetMaterial(0,Mat);
            if(Slot>=4){
                if(auto* Mat=Look.Mat(TEXT("Needles")))Batch->SetMaterial(1,Mat);
            }
        }
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetCastShadow(Slot>=4);
        Batch->SetCullDistances(0,Slot<4?4800:9000);
        Batch->AddInstances(Near[Slot],false,false,false);
        Batch->RegisterComponent();
        UE_LOG(LogTemp,Display,TEXT("Near forest %s %d"),*Asset,Near[Slot].Num());
    }
    // Irregular clusters of loose stone beside the wheel paths. Interpolate the
    // same triangles as the road mesh, keeping each small stone partly buried.
    for(int I=17;Look.Tag!=TEXT("Loop") && I+16<Pack.Gravel.Num();I+=17){
        for(int Sign:{-1,1}){
            double Density=.52+.24*sin(I*.013+Sign)+.19*cos(.067*I);
            for(int J=0;J<(Look.Tag==TEXT("Morton")?17:31)*Density;++J){
                const double X=R();
                const double Y=J<3?R()*.95:3.8+4.2*sqrt(R());
                const int K=I-17+8+Sign*FMath::Clamp(FMath::FloorToInt(Y),0,7);
                const int L=K+Sign;
                // The diagonal joins the previous left vertex to the next right vertex.
                const FVector A(Pack.Gravel[FMath::Min(K,L)]),B(Pack.Gravel[FMath::Max(K,L)]);
                const FVector C(Pack.Gravel[FMath::Min(K,L)+17]),D(Pack.Gravel[FMath::Max(K,L)+17]);
                const double T=Sign<0?1.-FMath::Frac(Y):FMath::Frac(Y);
                const FVector P=X>T ? A*(1.-X)+C*(X-T)+D*T : A*(1.-T)+B*(T-X)+D*X;
                const double Draw=R();
                double Radius=.009+Draw*R()*(J>=3?.047:.017);
                const FLinearColor Tint=FMath::Lerp(FLinearColor(.099f,.09f,.077f),FLinearColor(.48f,.464f,.423f),float(R()));
                const double StoneYaw=R()*PI;
                At(P).Stone(P,Radius,Radius*(.33+.42*R()),StoneYaw,Tint);
            }
        }
    }
    for(auto& Pair:Blocks)Pair.Value.Publish(Course,Look,9000);
    Blocks.Empty();
    // Uneven understory with saplings and broken crowns alongside the tall canopy.
    for(const auto& Tree:Pack.Trees){
        FVector Base(Tree.X,-Tree.Y,Tree.Z-.18);
        double D=Look.Margin(Pack,Base);
        if(D<2.45||D>28.||R()<.43)continue;
        auto& Block=At(Base);
        const bool Fir=R()<.48;
        const double H=FMath::Clamp(Tree.W*(.32+.47*R()),1.8,12.);
        const double AxisY=(R()-.5)*.55;
        FVector Axis((R()-.5)*.55,AxisY,H);
        Block.Stem(Base,Axis,.017*H,.009,R()<.14?FLinearColor(.54f,.50f,.44f):FLinearColor(.10f,.079f,.053f));
        FLinearColor Hue=Fir?FLinearColor(.036f,.081f,.043f):FLinearColor(.068f,.141f,.03f);
        Hue*=float(.62+.87*R());
        for(int J=0;J<30;J++){
            const double T=.18+.81*(J+R())/30.;
            double Theta=J*2.4+R()*.5;
            FVector Out(cos(Theta),sin(Theta),0);
            double W=H*(Fir?.10+.22*(1.-T):.21+.077*sin(T*PI))*(.7+.49*R());
            FVector Origin=Base+Axis*T;
            Block.Card(Origin,Theta+PI*.5,W*1.34,Out*W*.82+FVector(0,0,W*(Fir?.26:.63)),Fir?3:1,Hue);
        }
    }
    for(auto& Pair:Blocks)Pair.Value.Publish(Course,Look,15500);
}

static void Atmosphere(ACarHillCourse& Course,const FLook& Look)
{
    for(auto& Group:Course.Forest)if(Group && Group->GetStaticMesh())Look.Crown(Group.Get());
    auto* Grade=NewObject<UPostProcessComponent>(&Course);
    Grade->SetupAttachment(Course.GetRootComponent());
    Grade->bUnbound=true;
    Grade->Priority=40.f;
    auto& S=Grade->Settings;
    S.bOverride_ColorSaturation=true;
    S.ColorSaturation=FVector4(1.,1.,1.,.89);
    S.bOverride_ColorContrast=true;
    S.ColorContrast=FVector4(1.,1.,1.,1.065);
    S.bOverride_ColorGain=true;
    S.ColorGain=FVector4(.96,1.,1.035,1.);
    S.bOverride_ColorGainHighlights=true;
    S.ColorGainHighlights=FVector4(.92,.94,.97,1.);
    S.bOverride_ColorGainShadows=true;
    S.ColorGainShadows=FVector4(.91,.99,1.06,1.);
    S.bOverride_AmbientOcclusionIntensity=true;
    S.AmbientOcclusionIntensity=1.35f;
    S.bOverride_AmbientOcclusionRadius=true;
    S.AmbientOcclusionRadius=95.f;
    S.bOverride_VignetteIntensity=true;
    S.VignetteIntensity=.26f;
    S.bOverride_BloomIntensity=true;
    S.BloomIntensity=.095f;
    Grade->RegisterComponent();
    auto* Haze=NewObject<UExponentialHeightFogComponent>(&Course);
    Haze->SetupAttachment(Course.GetRootComponent());
    Haze->SetRelativeLocation(FVector(0,0,Look.Tag.IsEmpty()?32000:48500));
    Haze->SetFogDensity(.008f);
    Haze->SetFogHeightFalloff(.084f);
    Haze->SetStartDistance(1150.f);
    Haze->SetFogMaxOpacity(.58f);
    Haze->SetFogInscatteringColor(FLinearColor(.29f,.39f,.5f));
    Haze->RegisterComponent();
}
}
