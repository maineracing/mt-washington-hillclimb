// Use the original Mini Rally terrain vertices, contact material and centerline.
// Sample a separate strip for measuring distance to the verge. Never collide with it.
bool FinishForest(AActor* Site,USplineComponent* Path,FRallyMesh& Floor,UMaterialInterface* Earth)
{
    if(FParse::Param(FCommandLine::Get(),TEXT("OriginalForest")))return false;
    FPack Pack;
    Pack.Key=TEXT("mini-loop");
    Pack.Length=Path->GetSplineLength()*.01;
    Pack.Start=0;
    Pack.Finish=FMath::CeilToInt(Pack.Length);
    const auto Local=ESplineCoordinateSpace::Local;
    for(int I=0;I<=Pack.Finish;++I){
        const float S=Path->GetSplineLength()*I/Pack.Finish;
        const FVector P=Path->GetLocationAtDistanceAlongSpline(S,Local)*.01;
        const FVector Side=Path->GetRightVectorAtDistanceAlongSpline(S,Local).GetSafeNormal2D();
        for(int J=-8;J<=8;++J)Pack.Gravel.Add(FVector3f(P+Side*(.77*J)));
    }
    Pond::FLook Look;
    if(!Look.Init(Pack))return false;
    TArray<float> Distances;
    for(int I=0;I<Floor.Positions.Num();++I){
        const FVector P=Floor.Positions[I]*.01;
        const double D=Look.Margin(Pack,P);
        Distances.Add(float(D));
        Floor.Colors[I]=Pond::FLook::Soil(P,D);
        Pack.Terrain.Add(FVector3f(P));
    }
    Pack.Faces=Floor.Indices;
    Floor.Install(Site,Look.Bank,true,Earth->GetPhysicalMaterial());
    TArray<UHierarchicalInstancedStaticMeshComponent*> Trees;
    Site->GetComponents(Trees);
    for(auto* Group:Trees){
        if(!Group->GetStaticMesh())continue;
        Look.Crown(Group);
        for(int I=0;I<Group->GetInstanceCount();++I){
            FTransform Pose;
            if(!Group->GetInstanceTransform(I,Pose,false))continue;
            const FVector P=Pose.GetLocation()*.01;
            const float Height=Group->GetStaticMesh()->GetBoundingBox().GetSize().Z*Pose.GetScale3D().Z*.01;
            Pack.Trees.Emplace(float(P.X),float(-P.Y),float(P.Z),Height);
        }
    }
    Pond::Meadow(*Site,Pack,Look,Distances);
    // Loop scenery persists in the world. Keep grading inside the test facility.
    auto* Bounds=NewObject<UBoxComponent>(Site);
    Bounds->SetupAttachment(Path);
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bounds->SetCanEverAffectNavigation(false);
    Bounds->SetBoxExtent(FVector(39500,37000,12000));
    Bounds->RegisterComponent();
    auto* Grade=NewObject<UPostProcessComponent>(Site);
    Grade->SetupAttachment(Bounds);
    Grade->bUnbound=false;
    Grade->Priority=40.f;
    auto& S=Grade->Settings;
    S.bOverride_ColorSaturation=true;S.ColorSaturation=FVector4(1.,1.,1.,.88);
    S.bOverride_ColorContrast=true;S.ColorContrast=FVector4(1.,1.,1.,1.045);
    S.bOverride_AmbientOcclusionIntensity=true;S.AmbientOcclusionIntensity=1.28f;
    S.bOverride_BloomIntensity=true;S.BloomIntensity=.09f;
    Grade->RegisterComponent();
    return true;
}
