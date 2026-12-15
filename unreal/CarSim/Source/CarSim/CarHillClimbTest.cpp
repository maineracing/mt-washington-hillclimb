#include "CarLab.h"
#include "CarGamepadTest.h"
#include "UnrealClient.h"
#include "CarMovement.h"
#include "CarHillClimb.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/InputComponent.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/VolumetricCloudComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

void ACarLabGameMode::RecordHillObstacleHit(AActor* Self, AActor* Other, FVector Impulse, const FHitResult& Hit)
{
    if (Other && Other->ActorHasTag(ExpectedHillObstacle) && Impulse.SizeSquared()>0.)
        WorkflowReference->SetBoolField(ExpectedHillObstacle.ToString(), true);
}

void ACarLabGameMode::TickHillObstacleTest(ACarPawn* C)
{
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        C->OnActorHit.AddDynamic(this, &ACarLabGameMode::RecordHillObstacleHit);
    }
    auto& Course = *C->HillCourse;
    UHierarchicalInstancedStaticMeshComponent* Posts = nullptr;
    for (const auto& Group : Course.Roadside)
        if (Group && Group->GetFName()==TEXT("EdgePost")) Posts = Group;

    if (WorkflowStage == 0) {
        TMap<FName, UStaticMeshComponent*> Solids;
        for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
            if (It->GetLevel()==Course.GetLevel() && It->GetStaticMeshComponent()->GetCollisionResponseToChannel(ECC_Vehicle)==ECR_Block)
                for (FName Tag : It->Tags) Solids.Add(Tag, It->GetStaticMeshComponent());

        // Test simple physics queries against the live, streamed transforms across the course.
        int32 Samples = 0, Hits = 0, Groups = 0;
        auto CheckInstances = [&](const UHierarchicalInstancedStaticMeshComponent* Group, FName Tag, double Height) {
            auto* Solid = Solids.FindRef(Tag);
            if (!Group || !Group->GetInstanceCount() || !Solid) return;
            ++Groups;
            for (int32 I=0; I<Group->GetInstanceCount(); ++I) {
                FTransform T;
                Group->GetInstanceTransform(I, T, true);
                if (T.GetScale3D().IsNearlyZero()) continue; // Suppressed Blender instances.
                const FVector P = T.TransformPosition(FVector(0.,0.,Height));
                const FVector Ray = T.TransformVector(FVector(160.,0.,0.));
                FHitResult Hit;
                ++Samples;
                if (Solid->LineTraceComponent(Hit, P-Ray, P+Ray, FCollisionQueryParams::DefaultQueryParam))
                    ++Hits;
                else
                    UE_LOG(LogTemp, Warning, TEXT("Missing hill collision for %s instance %d at %s (scale %s)"),
                        *Tag.ToString(), I, *T.GetLocation().ToString(), *T.GetScale3D().ToString());
            }
        };
        int32 LayeredTrees=0;
        for (int32 I=0; I<Course.Forest.Num(); ++I) {
            const auto* Trees=Course.Forest[I].Get();
            const UStaticMesh* Mesh=Trees ? Trees->GetStaticMesh() : nullptr;
            if (Mesh && Mesh->GetNumLODs()==2 && Mesh->GetMaterial(0) && Mesh->GetMaterial(1) &&
                Mesh->GetMaterial(0)!=Mesh->GetMaterial(1) && Trees->GetCollisionEnabled()==ECollisionEnabled::NoCollision)
                ++LayeredTrees;
            CheckInstances(Trees, FName(*FString::Printf(TEXT("HillTree%dTrunks"), I)), 100.);
        }
        const auto* Clouds=Course.FindComponentByClass<UVolumetricCloudComponent>();
        const bool Sky=Clouds && Clouds->IsRegistered() && Clouds->IsVisible();
        WorkflowReference->SetBoolField(TEXT("stage_cloud_layer"),Sky);
        WorkflowReference->SetNumberField(TEXT("two_lod_tree_species"),LayeredTrees);
        for (const auto& Group : Course.Roadside)
            if (Group && Group->GetFName()==TEXT("Granite"))
                CheckInstances(Group, TEXT("HillGraniteCollision"), 18.);
        int32 Detectable=0;
        if (Posts) {
            for (int32 I=0; I<Posts->GetInstanceCount(); ++I) {
                FTransform T;
                Posts->GetInstanceTransform(I,T,true);
                const FVector Center=T.TransformPosition(FVector(0,0,50));
                const FBox Probe=FBox::BuildAABB(Center,FVector(10.));
                if (Posts->GetInstancesOverlappingBox(Probe,true).Contains(I)) ++Detectable;
            }
        }
        WorkflowReference->SetNumberField(TEXT("breakaway_posts"),Detectable);
        auto Crosses = [&](FName Tag, FVector From, FVector To) {
            FHitResult Hit;
            auto* Solid = Solids.FindRef(Tag);
            return Solid && Solid->LineTraceComponent(Hit, From, To, FCollisionQueryParams::DefaultQueryParam);
        };
        // Scan the shoulder at board height on either side of the two timing lines.
        int32 Boards = 0;
        for (int32 End : {0, Course.Road.Num()-1}) {
            const auto Pose = Course.Grid(FMath::Min(End, Course.Road.Num()-2));
            const auto P = Course.GetActorTransform().TransformPosition(Course.Road[End]);
            const FVector Along = Pose.GetUnitAxis(EAxis::X)*450.;
            for (int32 Side : {-1, 1}) {
                bool FoundBoard = false;
                for (int32 Offset=310; Offset<=480 && !FoundBoard; Offset+=5)
                    for (int32 Z=70; Z<=210 && !FoundBoard; Z+=20) {
                        const FVector Origin = P + Side*Offset*Pose.GetUnitAxis(EAxis::Y) + FVector(0,0,Z);
                        FoundBoard = Crosses(TEXT("HillTimingFurnitureCollision"), Origin-Along, Origin+Along);
                    }
                Boards += FoundBoard;
            }
        }
        // A gate must straddle the road with both feet on the shoulder.
        // Trace at bumper height and independently check the driving corridor.
        int32 GateFeet=0;
        bool ClearGates=true;
        for (int32 I=0; I<Course.SplitStations.Num()+2; ++I) {
            const bool Arch=I<2;
            const FName Tag=Arch ? FName(I==0?TEXT("HillStartArch"):TEXT("HillFinishArch")) :
                FName(*FString::Printf(TEXT("HillSplit%d"),I-1));
            const double S=Arch ? (I==0?0.:Course.DistanceM) : Course.SplitStations[I-2];
            const FVector Center=Course.GetActorTransform().TransformPosition(Course.At(S))+FVector(0,0,60);
            const FVector Forward=(Course.At(S+2.)-Course.At(S-2.)).GetSafeNormal2D();
            const FVector Across=FVector::CrossProduct(FVector::UpVector,Forward);
            for (int32 Side : {-1,1}) {
                const FVector Foot=Center+Side*(Arch?412.:398.)*Across;
                GateFeet+=Crosses(Tag,Foot-100.*Forward,Foot+100.*Forward);
            }
            ClearGates &= !Crosses(Tag,Center-320.*Across,Center+320.*Across);
        }
        WorkflowReference->SetNumberField(TEXT("event_gate_feet"),GateFeet);
        WorkflowReference->SetBoolField(TEXT("gate_corridors_clear"),ClearGates);
        const FVector Summit = Course.GetActorTransform().TransformPosition(Course.Road.Last());
        bool FoundRoof = false;
        for (int32 X=-15000; X<=15000 && !FoundRoof; X+=1000)
            for (int32 Y=-15000; Y<=15000 && !FoundRoof; Y+=1000) {
                const FVector P = Summit+FVector(X,Y,0);
                FoundRoof = Crosses(TEXT("HillBuildings"), P+FVector(0,0,10000), P-FVector(0,0,10000));
            }
        WorkflowReference->SetNumberField(TEXT("timing_boards"), Boards);
        WorkflowReference->SetBoolField(TEXT("summit_building"), FoundRoof);
        WorkflowReference->SetNumberField(TEXT("samples"), Samples);
        WorkflowReference->SetNumberField(TEXT("hits"), Hits);
        if (!Sky || LayeredTrees!=4 || !Detectable || Detectable!=Posts->GetInstanceCount() ||
            Groups!=5 || Samples!=Hits || Boards!=4 || !FoundRoof || GateFeet!=12 || !ClearGates) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
    }
    if (WorkflowStage==0 || WorkflowStage==2) {
        const bool Tree = WorkflowStage==0;
        const auto* Group = Tree ? Course.Forest[0].Get() : Posts;
        const FVector Road = Course.Grid(Tree ? 650 : 14).GetLocation();
        double Nearest = TNumericLimits<double>::Max();
        for (int32 I=0; I<Group->GetInstanceCount(); ++I) {
            FTransform T;
            Group->GetInstanceTransform(I, T, true);
            const double D = FVector::DistSquared2D(T.GetLocation(), Road);
            if (D<Nearest) {
                Nearest=D;
                DriveStart=T.GetLocation();
                if (!Tree) WorkflowReference->SetNumberField(TEXT("target_post"),I);
            }
        }
        const FVector Aim = (DriveStart-Road).GetSafeNormal2D();
        if (Tree) {
            const FVector Beside = DriveStart + 110.*FVector::CrossProduct(Aim,FVector::UpVector) + FVector(0,0,170);
            FHitResult Hit;
            const bool Clear = !GetWorld()->LineTraceSingleByChannel(Hit, Beside-60.*Aim, Beside+60.*Aim, ECC_Vehicle);
            WorkflowReference->SetBoolField(TEXT("beside_trunk_clear"), Clear);
            if (!Clear) {
                bWroteReport = true;
                WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
                return;
            }
        }
        if (!Tree) {
            // Sweep past the post with a clear gap outside the passenger door.
            const FVector Side=FVector::CrossProduct(FVector::UpVector,Aim);
            const FTransform Miss(Aim.Rotation(),DriveStart+310.*Aim+125.*Side);
            const bool Clear=!Course.StrikeEdgePosts(Miss,620.*Aim,2500.*Aim);
            WorkflowReference->SetBoolField(TEXT("near_miss_clear"),Clear);
        }
        const FVector Start = DriveStart - 670.*Aim + FVector(0,0,Tree ? 120. : 15.);
        ExpectedHillObstacle = Tree ? TEXT("HillTree0Trunks") : TEXT("HillEdgePostCollision");
        WorkflowReference->SetBoolField(ExpectedHillObstacle.ToString(), false);
        C->ResetCar();
        C->Hill.HoldingGrid = false;
        C->GetMesh()->SetAllBodiesNotifyRigidBodyCollision(true);
        C->SetActorLocationAndRotation(Start, Aim.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
        C->GetMesh()->SetPhysicsLinearVelocity(2500.*Aim);
        C->GetMesh()->WakeAllRigidBodies();
        Elapsed=0.f;
        ++WorkflowStage;
        return;
    }
    if (Elapsed<.45f) return;
    const bool Struck = WorkflowReference->GetBoolField(ExpectedHillObstacle.ToString());
    const double Speed = C->GetMesh()->GetPhysicsLinearVelocity().Size2D()*.036;
    WorkflowReference->SetNumberField(ExpectedHillObstacle.ToString()+TEXT("_exit_kmh"), Speed);
    if (WorkflowStage==1) {
        if (Struck && Speed<45.) { ++WorkflowStage; return; }
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),false);
        return;
    }
    const int32 Index=int32(WorkflowReference->GetNumberField(TEXT("target_post")));
    FTransform Post;
    Posts->GetInstanceTransform(Index,Post,true);
    const bool Broken=Course.BrokenPostCount()==1 && Post.GetScale3D().IsNearlyZero();
    WorkflowReference->SetBoolField(TEXT("only_target_post_broke"),Broken);
    bool Tumbling=false;
    for (AActor* Actor : Course.GetLevel()->Actors) {
        if (!IsValid(Actor) || !Actor->ActorHasTag(TEXT("HillLoosePost"))) continue;
        const auto* Body=Cast<UBoxComponent>(Actor->GetRootComponent());
        Tumbling=Body && Body->IsSimulatingPhysics() && Body->GetCollisionResponseToChannel(ECC_Vehicle)==ECR_Ignore &&
            FVector::Dist2D(DriveStart,Actor->GetActorLocation())>40. && Body->GetPhysicsAngularVelocityInRadians().Size()>1.;
    }
    WorkflowReference->SetBoolField(TEXT("post_tumbling_clear_of_car"),Tumbling);
    C->Hill.Started=true;
    C->RecoverHillClimb();
    Posts->GetInstanceTransform(Index,Post,true);
    const bool StillBroken=Course.BrokenPostCount()==1 && Post.GetScale3D().IsNearlyZero();
    WorkflowReference->SetBoolField(TEXT("post_stays_down_on_recovery"),StillBroken);
    C->ResetCar();
    Posts->GetInstanceTransform(Index,Post,true);
    const bool Restored=Course.BrokenPostCount()==0 && Post.GetLocation().Equals(DriveStart,1.)
        && Post.GetScale3D().Equals(FVector::OneVector,.01);
    WorkflowReference->SetBoolField(TEXT("post_restored_on_restart"),Restored);
    // At low frame rates a grazing hit may start and end with the entire
    // car clear of the post. Sweeping through must still release it once.
    const FVector Sweep=Post.GetUnitAxis(EAxis::X);
    const FVector Right=Post.GetUnitAxis(EAxis::Y);
    const FTransform Past(Post.GetRotation(),DriveStart+310.*Sweep-95.*Right);
    const bool Clipped=Course.StrikeEdgePosts(Past,620.*Sweep,3800.*Sweep) &&
        !Course.StrikeEdgePosts(Past,620.*Sweep,3800.*Sweep) && Course.BrokenPostCount()==1;
    WorkflowReference->SetBoolField(TEXT("swept_glancing_hit_once"),Clipped);
    C->ResetCar();
    bWroteReport=true;
    WriteLabTest(TestName,WorkflowReference.ToSharedRef(),!Struck && Speed>70. && Broken && Tumbling && Clipped &&
        StillBroken && Restored && WorkflowReference->GetBoolField(TEXT("near_miss_clear")));
}

// Sweep a tire across the actual asphalt/gravel seam. Both mixed
// states must occur between the two single-material readings.
static bool CheckTreadTransition(ACarPawn* Car, const FTransform& Grid, bool Right, FJsonObject& Report)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(HillTread),false,Car);
    Query.bReturnPhysicalMaterial=true;
    const FVector Across=Grid.GetUnitAxis(EAxis::Y)*(Right ? 1. : -1.);
    const FVector Offset=Across*(Car->Movement()->Wheels[0]->WheelWidth/3.);
    TArray<TSharedPtr<FJsonValue>> Samples;
    float Pavement=0.f;
    for (int Cm=200; Cm<=395 && Samples.Num()<4; Cm+=2) {
        const FVector P=Grid.GetLocation()+Across*Cm;
        const FVector A=P+FVector(0,0,80), B=P-FVector(0,0,120);
        FHitResult Hit;
        if (!Car->GetWorld()->LineTraceSingleByChannel(Hit,A,B,ECC_WorldDynamic,Query) || !Hit.PhysMaterial.IsValid()) continue;
        const float Center=Hit.PhysMaterial->Friction;
        const auto Blend=Midnight2026::SampleTread(*Car->GetWorld(),Hit,A,B,Offset,Query,FCollisionResponseParams::DefaultResponseParam);
        const float Mu=Center*Blend.Grip;
        if (!Samples.Num() && Center>.65f) Pavement=Center;
        const float Fraction=Samples.Num()/3.f;
        if (Pavement>.65f && FMath::IsNearlyEqual(Mu,FMath::Lerp(Pavement,.34f,Fraction),.001f)) {
            for (const auto Tire : {ECarTire::Street,ECarTire::Dirt}) {
                FHitResult Mixed=Hit;
                const auto Contact=Midnight2026::SampleTread(*Car->GetWorld(),Mixed,A,B,Offset,Query,
                    FCollisionResponseParams::DefaultResponseParam,Tire);
                const auto Asphalt=CarTires::Contact(Tire,NAME_None);
                const auto Gravel=CarTires::Contact(Tire,TEXT("PM_LooseGravel"));
                if (!FMath::IsNearlyEqual(Contact.Response,FMath::Lerp(Asphalt.Response,Gravel.Response,Fraction),.001f) ||
                    !FMath::IsNearlyEqual(Center*Contact.Grip,FMath::Lerp(Pavement*Asphalt.Grip,.34f*Gravel.Grip,Fraction),.001f))
                    return false;
            }
            Samples.Add(MakeShared<FJsonValueNumber>(Mu));
        }
    }
    Report.SetArrayField(Right ? TEXT("right_tread_mu") : TEXT("left_tread_mu"),Samples);
    return Samples.Num()==4;
}

// Park across the seam and read the actual Chaos suspension contacts on each tire.
void ACarLabGameMode::TickHillShoulderTest(ACarPawn* C)
{
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        int32 Groups = 0;
        TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Scenery(C->HillCourse);
        for (const auto* Instances : Scenery) {
            if (Instances->ComponentHasTag(TEXT("HillRoadside")) && Instances->GetStaticMesh() && Instances->GetInstanceCount()>0 &&
                Instances->GetCollisionEnabled()==ECollisionEnabled::NoCollision && Instances->InstanceEndCullDistance>0)
                ++Groups;
        }
        WorkflowReference->SetNumberField(TEXT("roadside_groups"), Groups);
        if (Groups!=5) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
    }
    const bool Right = WorkflowStage >= 2;
    if (WorkflowStage % 2 == 0) {
        C->ResetCar();
        const auto& Course = *C->HillCourse;
        const int32 I = FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM);
        FTransform Pose = Course.Grid(I);
        Pose.AddToTranslation((Right ? 274. : -274.) * Pose.GetUnitAxis(EAxis::Y));
        C->SetActorTransform(Pose, false, nullptr, ETeleportType::TeleportPhysics);
        C->Hill.Segment = I;
        Elapsed = 0.f;
        ++WorkflowStage;
        return;
    }
    if (Elapsed < 1.5f) return;
    // Wait for the streamed collision meshes before probing the same cross section.
    const auto& Course=*C->HillCourse;
    const int32 GridIndex=FMath::RoundToInt(320.*(Course.Road.Num()-1)/Course.DistanceM);
    bool Matched=CheckTreadTransition(C,Course.Grid(GridIndex),Right,*WorkflowReference);
    TArray<TSharedPtr<FJsonValue>> Grip;
    for (int32 I=0; I<4; ++I) {
        const auto& Tire = C->Movement()->GetWheelState(I);
        const auto* Surface = Tire.PhysMaterial.Get();
        const bool OnGravel = (I%2 == 1) == Right;
        const double Mu = Surface ? Surface->Friction : -1.;
        Grip.Add(MakeShared<FJsonValueNumber>(Mu));
        Matched &= Tire.bInContact && (OnGravel ? FMath::IsNearlyEqual(Mu, .34, .001) : Mu > .65);
    }
    WorkflowReference->SetArrayField(Right ? TEXT("right_shoulder") : TEXT("left_shoulder"), Grip);
    if (!Matched || Right) {
        bWroteReport = true;
        WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Matched);
        return;
    }
    ++WorkflowStage;
}

// Start facing down the grade on the actual stage. After placing the car,
// use only player inputs, including lifting and unwinding near the exit.
void ACarLabGameMode::TickHillTurnaroundTest(ACarPawn* C)
{
    const float Sign=TestName.EndsWith(TEXT("left")) ? -1.f : 1.f;
    static const bool Frames=FParse::Param(FCommandLine::Get(),TEXT("TireFrames"));
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        int32 TC;
        if (FParse::Value(FCommandLine::Get(),TEXT("TurnTC="),TC))
            C->DriverAids.Traction=ECarAssist(FMath::Clamp(TC,0,3));
        C->DriveHillClimb();
        Elapsed=0.f;
        return;
    }
    auto& Report=*WorkflowReference;
    auto Finish=[&](bool OK) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),OK);
    };
    if (!C->IsRaceHill()) { Finish(false); return; }
    const auto& Course=*C->HillCourse;
    if (WorkflowStage==0) {
        if (Elapsed<.5f) return;
        float Station=320.f;
        FParse::Value(FCommandLine::Get(),TEXT("TurnStation="),Station);
        const int32 I=FMath::Clamp(FMath::RoundToInt(Station*(Course.Road.Num()-1)/Course.DistanceM),0,Course.Road.Num()-2);
        FTransform Pose=Course.Grid(I);
        Pose.SetRotation(Pose.GetRotation()*FQuat(FVector::UpVector,PI));
        C->SetActorTransform(Pose,false,nullptr,ETeleportType::TeleportPhysics);
        C->Hill.Segment=I;
        C->Hill.HasPrevious=false;
        C->Hill.HoldingGrid=false;
        C->Hill.Started=true;
        C->SetControls(0,1,0);
        if (Frames) {
            GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD=false;
            C->DriveView=ECarDriveView::Overhead;
            C->ApplyCameraView();
            C->CameraBoom->bInheritYaw=false;
            C->CameraBoom->TargetArmLength=1000.f;
            C->CameraBoom->SetRelativeRotation(FRotator(-56,Pose.Rotator().Yaw+158,0));
        }
        Report.SetNumberField(TEXT("station_m"),Station);
        Report.SetStringField(TEXT("traction_control"),FCarDriverAids::Label(C->DriverAids.Traction));
        WorkflowStage=1;
        Elapsed=0.f;
        return;
    }
    if (Frames && Elapsed>.8f)
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("turn_%06llu.png"),GFrameCounter),false,false);
    if (!Frames && FApp::CanEverRender() && Elapsed>=1.25f && Elapsed-GetWorld()->GetDeltaSeconds()<1.25f)
        FScreenshotRequest::RequestScreenshot(TEXT("turnaround_hint.png"),false,false);
    if (Elapsed<1.5f) return;
    if (WorkflowStage==1) {
        StartYaw=C->GetActorRotation().Yaw;
        DriveStart=C->GetActorLocation();
        WorkflowStage=2;
    }
    const float Yaw=C->GetActorRotation().Yaw;
    TurnYaw+=Sign*FMath::FindDeltaAngleDegrees(StartYaw,Yaw);
    StartYaw=Yaw;
    const FVector Here=Course.GetActorTransform().InverseTransformPosition(C->GetActorLocation());
    const double S=C->Hill.DistanceM;
    const FVector Along=(Course.At(S+2.)-Course.At(S-2.)).GetSafeNormal2D();
    const double Offset=FMath::Abs(FVector::CrossProduct(Along,Here-Course.At(S)).Z)*.01;
    TurnTravelM=FMath::Max(TurnTravelM,Offset);
    MaxSpeed=FMath::Max(MaxSpeed,float(C->GetVelocity().Size2D()*.036));
    const double Error=FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,float(Along.Rotation().Yaw)));
    if (WorkflowStage==2 && Error<=18.) {
        Report.SetNumberField(TEXT("lift_s"),Elapsed-1.5f);
        LastHillMilestone=Elapsed;
        WorkflowStage=3;
    }
    {
        TGuardValue<bool> Human(C->bTestMode,false);
        C->SteeringInput(WorkflowStage==2 ? Sign : 0.f);
        C->ThrottleInput(WorkflowStage==2 ? 1.f : .12f);
    }
    if (WorkflowStage==2 && Elapsed<6.f && TurnTravelM<5.) return;
    if (WorkflowStage==3 && Elapsed-LastHillMilestone<1.f) return;
    const double Spin=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    Report.SetNumberField(TEXT("rotation_deg"),TurnYaw);
    Report.SetNumberField(TEXT("heading_error_deg"),Error);
    Report.SetNumberField(TEXT("yaw_after_lift_deg_s"),Spin);
    Report.SetNumberField(TEXT("peak_speed_kmh"),MaxSpeed);
    Report.SetNumberField(TEXT("max_offset_m"),TurnTravelM);
    Report.SetNumberField(TEXT("travel_m"),FVector::Dist2D(DriveStart,C->GetActorLocation())*.01);
    Finish(WorkflowStage==3 && Error<25. && Spin<20. && MaxSpeed<22. && TurnTravelM<3.05 &&
        !C->Hill.OffRoad && !C->Hill.RejoinM.IsSet() && !C->Hill.Recoveries && !Course.BrokenPostCount());
}

// Launch through the normal driving inputs and measure continuous rotation and recovery.
void ACarLabGameMode::TickPowerTurnTest(ACarPawn* C)
{
    const bool Summit = TestName.Contains(TEXT("summit"));
    const bool Rolling = TestName.Contains(TEXT("rolling"));
    const bool LightThrottle = TestName.Contains(TEXT("light"));
    const float Sign = TestName.EndsWith(TEXT("left")) ? -1.f : 1.f;
    auto Finish = [&](bool Passed) {
        bWroteReport=true;
        WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Passed);
    };
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        if (TestName.Contains(TEXT("_tc_"))) C->DriverAids.Traction=ECarAssist::High;
        if (Summit) C->DriveHillClimb();
        else C->DrivePad();
        Elapsed=0.f;
        return;
    }
    if (WorkflowStage==0) {
        if (Elapsed<.5f) return;
        if (Summit) {
            if (!C->HillCourse) { Finish(false); return; }
            const FRotator Along(0,-64,0);
            const FVector Pos=C->HillCourse->GetActorTransform().TransformPosition(FVector(11700,5200,189000))
                - Sign*440.*Along.RotateVector(FVector::RightVector);
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByChannel(Hit,Pos+FVector(0,0,3000),Pos-FVector(0,0,3000),ECC_WorldDynamic)
                || !Hit.GetActor()->ActorHasTag(TEXT("HillSummitParking"))) { Finish(false); return; }
            C->SetActorLocationAndRotation(Hit.ImpactPoint+FVector(0,0,15),Along,false,nullptr,ETeleportType::TeleportPhysics);
        }
        WorkflowStage=1;
        Elapsed=0.f;
    }
    constexpr float Settle=1.5f, Lift=Settle+7.f;
    if (Rolling && WorkflowStage==1) {
        if (Elapsed>8.f) { Finish(false); return; }
        if (C->Movement()->GetForwardSpeed()<240.f) {
            TGuardValue<bool> Human(C->bTestMode,false);
            C->SteeringInput(0);
            C->ThrottleInput(.55f);
            return;
        }
        Elapsed=Settle;
    }
    {
        TGuardValue<bool> Human(C->bTestMode,false);
        C->SteeringInput(Elapsed<Lift ? Sign : 0.f);
        const float LaunchThrottle=LightThrottle ? .4f : 1.f;
        C->ThrottleInput(Elapsed<Settle ? 0.f : Elapsed<Lift ? LaunchThrottle : .15f);
    }
    if (Elapsed<Settle) return;
    const float Heading=C->GetActorRotation().Yaw;
    if (WorkflowStage==1) {
        DriveStart=C->GetActorLocation();
        StartYaw=Heading;
        TurnYaw=0.f;
        WorkflowReference->SetNumberField(TEXT("entry_kmh"),C->GetVelocity().Size2D()*.036);
        WorkflowStage=2;
    }
    if (Elapsed<Lift) {
        TurnYaw+=Sign*FMath::FindDeltaAngleDegrees(StartYaw,Heading);
        if (TurnYaw>=180.f && !WorkflowReference->HasField(TEXT("half_turn_s")))
            WorkflowReference->SetNumberField(TEXT("half_turn_s"),Elapsed-Settle);
        if (TurnYaw>=360.f && !WorkflowReference->HasField(TEXT("full_turn_s")))
            WorkflowReference->SetNumberField(TEXT("full_turn_s"),Elapsed-Settle);
        StartYaw=Heading;
        MaxSpeed=FMath::Max(MaxSpeed,float(C->GetVelocity().Size2D()*.036));
        TurnTravelM=FMath::Max(TurnTravelM,FVector::Dist2D(DriveStart,C->GetActorLocation())*.01);
        if (Summit) {
            FHitResult Ground;
            const FVector At=C->GetActorLocation(), Up(0,0,150);
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PowerTurnSurface),false,C);
            if (!GetWorld()->LineTraceSingleByChannel(Ground,At+Up,At-Up,ECC_WorldDynamic,Query)
                || !Ground.GetActor()->ActorHasTag(TEXT("HillSummitParking")))
                WorkflowReference->SetBoolField(TEXT("left_pavement"),true);
        }
        // Average over the developed slide, including the part of each donut
        // when the chassis briefly lines up with its direction of travel.
        if (Elapsed>Settle+2.5f) {
            if (!WorkflowReference->HasField(TEXT("rotation_at_2_5_s")))
                WorkflowReference->SetNumberField(TEXT("rotation_at_2_5_s"),TurnYaw);
            const FVector V=C->GetActorTransform().InverseTransformVectorNoScale(C->GetVelocity());
            const double Dt=GetWorld()->GetDeltaSeconds();
            TurnSlipSum+=Dt*FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(V.Y),FMath::Abs(V.X)));
            const auto& Left=C->Movement()->GetWheelState(2);
            const auto& Right=C->Movement()->GetWheelState(3);
            TurnWheelspinSum+=Dt*.01*FMath::Max3(0.f,Left.bInContact ? Left.SlipMagnitude : 0.f,
                Right.bInContact ? Right.SlipMagnitude : 0.f);
            TurnSampleTime+=Dt;
        }
        return;
    }
    if (Elapsed<Lift+2.f) return;
    const double Slip=TurnSlipSum/TurnSampleTime, Spin=TurnWheelspinSum/TurnSampleTime;
    const double RemainingYaw=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    WorkflowReference->SetNumberField(TEXT("rotation_deg"),TurnYaw);
    WorkflowReference->SetNumberField(TEXT("sustained_body_slip_deg"),Slip);
    WorkflowReference->SetNumberField(TEXT("rear_wheelspin_m_s"),Spin);
    WorkflowReference->SetNumberField(TEXT("peak_speed_kmh"),MaxSpeed);
    WorkflowReference->SetNumberField(TEXT("max_distance_from_start_m"),TurnTravelM);
    WorkflowReference->SetNumberField(TEXT("yaw_rate_after_lift_deg_s"),RemainingYaw);
    const double Continued=TurnYaw-WorkflowReference->GetNumberField(TEXT("rotation_at_2_5_s"));
    const bool ExpectedSlide=LightThrottle ? Slip<15. && Spin<.35 :
        TurnYaw>=360. && Continued>=180. && Slip>20. && Spin>.35 && TurnTravelM<15.;
    Finish(ExpectedSlide && MaxSpeed<38. && RemainingYaw<18. && !WorkflowReference->HasField(TEXT("left_pavement")));
}

// Keep the stage setup on flat pavement for matched entries in either direction.
static void SetHillHandlingStart(ACarPawn* Car)
{
    Car->SetActorLocationAndRotation(FVector(-5500,4500,15), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
    Car->Hill.HoldingGrid = false;
    Car->Movement()->SetUseAutomaticGears(false);
    Car->Movement()->SetTargetGear(2, true);
}

// Repeat matched braking and launch inputs with each aid level. Sample actual
// tread speed from Chaos, independent of the renderer and the setup flags.
void ACarLabGameMode::TickDriverAidsTest(ACarPawn* C)
{
    if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& Report=*WorkflowReference;
    auto Finish=[&](bool Passed) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    const ECarAssist Level=ECarAssist(WorkflowStage%4);
    const bool Launch=WorkflowStage>=8, Hill=WorkflowStage>=4 && WorkflowStage<12;
    const TCHAR* Test=Launch ? (Hill ? TEXT("hill_launch") : TEXT("pad_launch")) :
        Hill ? TEXT("hill_trail_brake") : TEXT("pad_brake");
    auto Key=[&](ECarAssist L) { return FString(Test)+TEXT("_")+FCarDriverAids::Label(L); };
    auto* M=C->Movement();
    if (!bBenchTestStarted) {
        C->DriverAids=Launch ? FCarDriverAids{Level,ECarAssist::High} : FCarDriverAids{ECarAssist::Auto,Level};
        C->TireGrip=Launch ? .65f : 1.f;
        if (Hill) {
            C->DriveHillClimb();
            if (!C->IsRaceHill()) { Finish(false); return; }
            SetHillHandlingStart(C);
            M->SetTargetGear(Launch ? 1 : 3,true);
        } else C->DrivePad();
        TurnSlipSum=TurnSampleTime=0.;
        Elapsed=-1.5f;
        bBenchTestStarted=true;
        return;
    }
    const float Dt=GetWorld()->GetDeltaSeconds();
    auto Crossed=[&](float Time) { return Elapsed-Dt<Time && Elapsed>=Time; };
    if (!Launch && Crossed(-.35f)) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(2400,0,0));
        C->GetMesh()->WakeAllRigidBodies();
    }
    if (Crossed(0.f)) C->SetControls(Launch ? 1 : 0,Launch ? 0 : 1,Hill && !Launch ? .35f : 0.f);
    if (Elapsed<.15f) return;
    double Worst=0.;
    const float Speed=FMath::Max(100.f,FMath::Abs(M->GetForwardSpeed()));
    for (int32 I=0; I<4; ++I) {
        const auto& W=M->GetWheelState(I);
        if (!W.bInContact || W.SpringForce<10000.f) continue;
        Worst=FMath::Max(Worst,Launch ? W.SlipMagnitude*.01 : -W.SlipMagnitude/double(Speed));
        if (!Launch && W.bABSActivated) Report.SetBoolField(Key(Level)+TEXT("_active"),true);
    }
    TurnSlipSum+=Dt*Worst;
    TurnSampleTime+=Dt;
    if (Elapsed<1.f) return;
    Report.SetNumberField(Key(Level),TurnSlipSum/TurnSampleTime);
    bBenchTestStarted=false;
    if (Level==ECarAssist::High) {
        const double Off=Report.GetNumberField(Key(ECarAssist::Off)), Low=Report.GetNumberField(Key(ECarAssist::Low));
        const double Med=Report.GetNumberField(Key(ECarAssist::Medium)), High=Report.GetNumberField(Key(Level));
        bool OK=Off>Low && Low>Med && Med>High && High<.1;
        if (!Launch) OK&=Off>.5 && !Report.HasField(Key(ECarAssist::Off)+TEXT("_active")) &&
            Report.HasField(Key(ECarAssist::Low)+TEXT("_active")) && Report.HasField(Key(ECarAssist::Medium)+TEXT("_active")) &&
            Report.HasField(Key(ECarAssist::High)+TEXT("_active"));
        Report.SetBoolField(FString(Test)+TEXT("_passed"),OK);
    }
    if (++WorkflowStage==16) Finish(Report.GetBoolField(TEXT("pad_brake_passed")) &&
        Report.GetBoolField(TEXT("hill_trail_brake_passed")) && Report.GetBoolField(TEXT("hill_launch_passed")) &&
        Report.GetBoolField(TEXT("pad_launch_passed")));
}

// Exercise the player trigger path on the same flat asphalt as the handling tests.
void ACarLabGameMode::TickHillBrakeTest(ACarPawn* C)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerInput || !C->InputComponent) return;
    const float Pedal=TestName==TEXT("hill_brake_half") ? .5f : 1.f;
    auto Finish=[&](bool Passed) {
        bWroteReport=true;
        WorkflowReference->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->IsRaceHill()) { Finish(false); return; }
        SetHillHandlingStart(C);
        C->Movement()->SetTargetGear(3,true);
        Elapsed=0;
    }
    if (Elapsed<1.5f) return;
    if (Elapsed>10.f) { Finish(false); return; }
    if (WorkflowStage==0) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(2900,0,0));
        C->GetMesh()->WakeAllRigidBodies();
        WorkflowStage=1;
        return;
    }
    const float Speed=C->GetMesh()->GetPhysicsLinearVelocity().Size2D()*.036;
    if (WorkflowStage==1) {
        if (Speed>100.f || Elapsed<1.55f) return;
        DriveStart=C->GetActorLocation();
        LastHillMilestone=Elapsed;
        WorkflowReference->SetNumberField(TEXT("start_kmh"),Speed);
        WorkflowReference->SetNumberField(TEXT("trigger"),Pedal);
        WorkflowReference->SetNumberField(TEXT("front_brake_gain"),CastChecked<UCarMovement>(C->Movement())->Handling.FrontBrakeGain);
        WorkflowStage=2;
    }
    {
        TGuardValue<bool> Human(C->bTestMode,false);
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,Pedal,1));
        PC->PlayerInput->ProcessInputStack({C->InputComponent},GetWorld()->GetDeltaSeconds(),false);
    }
    if (Speed>1.f) return;
    const double Distance=FVector::Dist2D(DriveStart,C->GetActorLocation())*.01;
    const double Drift=FMath::Abs(C->GetActorLocation().Y-DriveStart.Y)*.01;
    WorkflowReference->SetNumberField(TEXT("distance_m"),Distance);
    WorkflowReference->SetNumberField(TEXT("time_s"),Elapsed-LastHillMilestone);
    WorkflowReference->SetNumberField(TEXT("lateral_drift_m"),Drift);
    WorkflowReference->SetNumberField(TEXT("end_kmh"),Speed);
    Finish(WorkflowReference->GetNumberField(TEXT("start_kmh"))>99.5 && !C->bReverse &&
        FMath::IsNearlyEqual(C->Brake,Pedal,.01f) && Drift<.5 && Distance>10. && Distance<75.);
}

void ACarLabGameMode::TickHillResponseTest(ACarPawn* C)
{
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerInput || !C->InputComponent) return;
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        SetHillHandlingStart(C);
        Elapsed = 0.f;
    }
    if (Elapsed < 1.5f) return;
    if (WorkflowStage == 0) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(1550,0,0));
        C->GetMesh()->WakeAllRigidBodies();
        WorkflowStage = 1;
    }
    const float Stick = Elapsed<2.f ? 0.f : Elapsed<2.65f ? .65f : Elapsed<3.30f ? -.65f : .20f;
    {
        TGuardValue<bool> Human(C->bTestMode, false);
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX, IE_Axis, Stick, 1));
        PC->PlayerInput->ProcessInputStack({C->InputComponent}, GetWorld()->GetDeltaSeconds(), false);
    }
    const float Wheel = .5f*(C->Movement()->Wheels[0]->GetSteerAngle()+C->Movement()->Wheels[1]->GetSteerAngle());
    const float YawRate = C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z;
    auto FirstCrossing = [&](const TCHAR* Name, float Start, bool Crossed) {
        if (Crossed && !WorkflowReference->HasField(Name))
            WorkflowReference->SetNumberField(Name, 1000.f*(Elapsed-Start));
    };
    if (Stick==.65f) {
        FirstCrossing(TEXT("turn_wheel_ms"), 2.f, Wheel>=2.f);
        FirstCrossing(TEXT("turn_yaw_ms"), 2.f, YawRate>=5.f);
    } else if (Stick==-.65f) {
        FirstCrossing(TEXT("reverse_wheel_ms"), 2.65f, Wheel<=-2.f);
        FirstCrossing(TEXT("reverse_yaw_ms"), 2.65f, YawRate<=-5.f);
    }
    if (Elapsed<3.8f) return;
    WorkflowReference->SetNumberField(TEXT("small_input_wheel_deg"), Wheel);
    bWroteReport = true;
    auto Within = [&](const TCHAR* Key, double MaxMs) {
        double Time;
        return WorkflowReference->TryGetNumberField(Key, Time) && Time>=0. && Time<=MaxMs;
    };
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Within(TEXT("turn_wheel_ms"), 95.)
        && Within(TEXT("turn_yaw_ms"), 110.) && Within(TEXT("reverse_wheel_ms"), 160.)
        && Within(TEXT("reverse_yaw_ms"), 185.) && Wheel>.12f && Wheel<1.f);
}

void ACarLabGameMode::TickHillHandlingTest(ACarPawn* C)
{
    const float TurnSign = TestName==TEXT("hill_handling_left") ? -1.f : 1.f;
    if (WorkflowStage == 0) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        SetHillHandlingStart(C);
        WorkflowStage = 1;
    }
    if (Elapsed < 2.f) return;
    if (WorkflowStage == 1) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(1500,0,0)); // 54 km/h
        C->GetMesh()->WakeAllRigidBodies();
        WorkflowStage = 2;
    }
    const float T = Elapsed - 2.25f;
    const bool Braking = T >= .75f && T < 1.45f;
    {
        TGuardValue<bool> HumanInput(C->bTestMode, false);
        const float Steer = T < 0.f || T >= 1.45f ? 0.f : Braking ? .84f : .5f;
        C->SteeringInput(TurnSign * Steer);
        C->ThrottleInput(T < .75f ? .2f : 0.f);
        const bool BrakingInSlide = T >= 2.5f && T < 2.9f;
        C->BrakeInput(Braking ? .85f : BrakingInSlide ? .4f : 0.f);
    }
    if (T >= 0.f && WorkflowStage == 2) {
        WorkflowReference->SetNumberField(TEXT("entry_kmh"), C->Movement()->GetForwardSpeed()*.036f);
        StartYaw = C->GetActorRotation().Yaw;
        WorkflowStage = 3;
    }
    if (T >= .75f && WorkflowStage == 3) {
        WorkflowReference->SetNumberField(TEXT("turn_in_heading_deg"), TurnSign * FMath::FindDeltaAngleDegrees(StartYaw, float(C->GetActorRotation().Yaw)));
        WorkflowStage = 4;
    }
    if (T < 2.5f) return;
    // Reproduce the beginning of a rear slide once. Then let the tires recover
    // under light braking with the wheel centered, without a scripted correction.
    if (WorkflowStage == 4) {
        USkeletalMeshComponent* Mesh = C->GetMesh();
        StartYaw = C->GetActorRotation().Yaw;
        FVector Velocity = FRotator(0, StartYaw - TurnSign * 12.f, 0).Vector() * 1250.f; // 45 km/h
        Velocity.Z = C->GetVelocity().Z;
        Mesh->SetPhysicsLinearVelocity(Velocity);
        FVector Spin = Mesh->GetPhysicsAngularVelocityInDegrees();
        Spin.Z = TurnSign * 65.f;
        Mesh->SetPhysicsAngularVelocityInDegrees(Spin);
        WorkflowStage = 5;
        return;
    }
    const FVector Local = C->GetActorTransform().InverseTransformVectorNoScale(C->GetVelocity());
    const float Sideslip = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Local.Y), Local.X));
    PeakBrakingSideslipDeg = FMath::Max(PeakBrakingSideslipDeg, Sideslip);
    if (T >= 3.f && !WorkflowReference->HasField(TEXT("slip_after_500ms_deg")))
        WorkflowReference->SetNumberField(TEXT("slip_after_500ms_deg"), Sideslip);
    if (T < 4.f) return;
    WorkflowReference->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
    WorkflowReference->SetNumberField(TEXT("peak_slide_deg"), PeakBrakingSideslipDeg);
    const float RecoveryRotation = TurnSign * FMath::FindDeltaAngleDegrees(StartYaw, float(C->GetActorRotation().Yaw));
    WorkflowReference->SetNumberField(TEXT("recovery_rotation_deg"), RecoveryRotation);
    WorkflowReference->SetNumberField(TEXT("remaining_slip_deg"), Sideslip);
    const double Entry = WorkflowReference->GetNumberField(TEXT("entry_kmh"));
    const double Heading = WorkflowReference->GetNumberField(TEXT("turn_in_heading_deg"));
    bWroteReport = true;
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(), Entry>51 && Entry<56 && Heading>17.5 && Heading<21
        && PeakBrakingSideslipDeg<26 && RecoveryRotation>0 && RecoveryRotation<54 && Sideslip<6);
}

// Measure the path of the car through a fast bend. Yaw alone can increase in a slide.
void ACarLabGameMode::TickHillCornerTest(ACarPawn* C)
{
    const float Sign = TestName == TEXT("hill_corner_left") ? -1.f : 1.f;
    if (WorkflowStage == 0) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
        SetHillHandlingStart(C);
        C->Movement()->SetTargetGear(3, true);
        WorkflowStage = 1;
    }
    if (Elapsed < 2.f) return;
    if (WorkflowStage == 1) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(2500,0,0));
        C->GetMesh()->WakeAllRigidBodies();
        WorkflowStage = 2;
    }
    {
        TGuardValue<bool> HumanInput(C->bTestMode, false);
        C->ThrottleInput(.25f);
        C->SteeringInput(.50f * Sign);
    }
    if (Elapsed < 2.6f) return;
    const FVector Velocity = C->GetVelocity();
    const float Heading = Velocity.Rotation().Yaw;
    if (WorkflowStage == 2) {
        StartYaw = Heading;
        DriveStart = C->GetActorLocation();
        WorkflowReference->SetNumberField(TEXT("entry_kmh"), Velocity.Size2D()*.036);
        WorkflowStage = 3;
    }
    if (Elapsed < 3.35f) return;
    const float Angle = Sign * FMath::FindDeltaAngleDegrees(StartYaw, Heading);
    const double ChordM = FVector::Dist2D(DriveStart,C->GetActorLocation())*.01;
    const double RadiusM = ChordM / (2.*FMath::Sin(FMath::DegreesToRadians(FMath::Max(.01f,Angle))*.5));
    const int32 Outside = Sign>0 ? 0 : 1;
    const auto Front = C->ReadCorner(Outside), Rear = C->ReadCorner(Outside+2);
    WorkflowReference->SetNumberField(TEXT("path_radius_m"), RadiusM);
    WorkflowReference->SetNumberField(TEXT("exit_kmh"), Velocity.Size2D()*.036);
    WorkflowReference->SetNumberField(TEXT("outside_front_slip_deg"), Front.SlipDeg);
    WorkflowReference->SetNumberField(TEXT("outside_rear_slip_deg"), Rear.SlipDeg);
    bWroteReport = true;
    const double Entry = WorkflowReference->GetNumberField(TEXT("entry_kmh"));
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(),
        Front.InContact && Rear.InContact && Entry>86. && Entry<88. && Velocity.Size2D()*.036>84.
        && Angle>0. && RadiusM>50. && RadiusM<61.);
}

void ACarLabGameMode::TickHillPowerTest(ACarPawn* C)
{
    struct FPass { const TCHAR* Name; float Throttle; };
    static constexpr FPass Passes[] = {{TEXT("light"), .2f}, {TEXT("medium"), .65f},
        {TEXT("high"), .85f}, {TEXT("power"), 1.f}};
    const FPass& Pass = Passes[HillPowerPass];
    const bool Unwind=TestName.StartsWith(TEXT("hill_exit"));
    const float TurnSign=TestName.EndsWith(TEXT("_left")) ? -1.f : 1.f;
    if (!WorkflowReference) {
        WorkflowReference = MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (!C->HillCourse) {
            bWroteReport = true;
            WriteLabTest(TestName, WorkflowReference.ToSharedRef(), false);
            return;
        }
    }
    if (WorkflowStage == 0) {
        WorkflowReference->SetObjectField(Pass.Name, MakeShared<FJsonObject>());
        C->ResetCar();
        SetHillHandlingStart(C);
        Elapsed = 0;
        WorkflowStage = 1;
        return;
    }
    if (Elapsed < 2.f) return;
    const auto Result = WorkflowReference->GetObjectField(Pass.Name);
    if (WorkflowStage == 1) {
        C->GetMesh()->SetPhysicsLinearVelocity(FVector(1260,0,0));
        C->GetMesh()->WakeAllRigidBodies();
        WorkflowStage = 2;
    }
    const float T = Elapsed - 2.f;
    const bool Exit = T >= 1.9f;
    const float CornerThrottle = T < .75f ? .20f : Pass.Throttle;
    {
        TGuardValue<bool> HumanInput(C->bTestMode, false);
        const float Remaining=Unwind ? 1.f-FMath::SmoothStep(.75f,1.9f,T) : 1.f;
        C->SteeringInput(Exit ? 0.f : TurnSign * .64f * Remaining);
        C->ThrottleInput(Exit ? 0.f : CornerThrottle);
    }
    const FVector Local = C->GetActorTransform().InverseTransformVectorNoScale(C->GetVelocity());
    // Positive when the nose points farther into the turn than the velocity.
    const float BodySlip = -TurnSign * FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
    const int32 Outside = TurnSign > 0.f ? 0 : 1;
    if (WorkflowStage == 2 && T >= .75f) {
        Result->SetNumberField(TEXT("power_start_s"),GetWorld()->GetTimeSeconds());
        Result->SetNumberField(TEXT("entry_kmh"), Local.X * .036f);
        WorkflowStage = 3;
    }
    if (WorkflowStage == 3 && Exit) {
        Result->SetNumberField(TEXT("power_end_s"),GetWorld()->GetTimeSeconds());
        Result->SetNumberField(TEXT("body_slip_deg"), BodySlip);
        Result->SetNumberField(TEXT("outside_front_slip_deg"), C->ReadCorner(Outside).SlipDeg);
        Result->SetNumberField(TEXT("outside_rear_slip_deg"), C->ReadCorner(Outside + 2).SlipDeg);
        const auto& InnerRear = C->Movement()->GetWheelState(3 - Outside);
        Result->SetNumberField(TEXT("inside_rear_wheelspin_m_s"), InnerRear.SlipMagnitude * .01f);
        Result->SetBoolField(TEXT("rear_tires_grounded"), InnerRear.bInContact && C->ReadCorner(Outside + 2).InContact);
        Result->SetNumberField(TEXT("exit_kmh"), Local.X * .036f);
        WorkflowStage = 4;
    }
    // Check the transient as the driver lifts and straightens, not just
    // the final settled state 1.5 seconds later.
    if (Exit) {
        double Peak=0.;
        Result->TryGetNumberField(TEXT("peak_exit_slip_deg"), Peak);
        Result->SetNumberField(TEXT("peak_exit_slip_deg"), FMath::Max(Peak, double(FMath::Abs(BodySlip))));
        if (T >= 2.4f && !Result->HasField(TEXT("slip_after_500ms_deg")))
            Result->SetNumberField(TEXT("slip_after_500ms_deg"), BodySlip);
        if (FMath::Abs(BodySlip)>1.f)
            Result->SetNumberField(TEXT("last_above_1deg_s"), T-1.9f);
    }
    if (T < 3.4f) return;
    Result->SetNumberField(TEXT("recovered_slip_deg"), BodySlip);
    if (++HillPowerPass < UE_ARRAY_COUNT(Passes)) {
        WorkflowStage = 0;
        return;
    }
    bWroteReport = true;
    const auto Light = WorkflowReference->GetObjectField(TEXT("light"));
    const auto Medium = WorkflowReference->GetObjectField(TEXT("medium"));
    const auto Full = WorkflowReference->GetObjectField(TEXT("power"));
    const double Entry = Light->GetNumberField(TEXT("entry_kmh"));
    if (C->IsRaceHill()) {
        WorkflowReference->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
        // On race tires the controller should put power down and recover
        // cleanly. The Lab profile below specifically tests induced wheelspin.
        WriteLabTest(TestName, WorkflowReference.ToSharedRef(),
            Entry>42 && Entry<46 && Full->GetNumberField(TEXT("exit_kmh"))>Entry+7
            && Full->GetBoolField(TEXT("rear_tires_grounded"))
            && FMath::Abs(Full->GetNumberField(TEXT("inside_rear_wheelspin_m_s")))<.5
            && Full->GetNumberField(TEXT("peak_exit_slip_deg"))<5 && FMath::Abs(BodySlip)<1);
        return;
    }
    const double LightSlip = Light->GetNumberField(TEXT("body_slip_deg"));
    const double MediumSlip = Medium->GetNumberField(TEXT("body_slip_deg"));
    const double HighSlip = WorkflowReference->GetObjectField(TEXT("high"))->GetNumberField(TEXT("body_slip_deg"));
    const double FullSlip = Full->GetNumberField(TEXT("body_slip_deg"));
    WriteLabTest(TestName, WorkflowReference.ToSharedRef(),
        Entry > 42. && Entry < 44. && FMath::Abs(Entry - Medium->GetNumberField(TEXT("entry_kmh"))) < .5
        && FMath::Abs(Entry - Full->GetNumberField(TEXT("entry_kmh"))) < .5
        && LightSlip < 1. && MediumSlip > LightSlip && HighSlip > MediumSlip && HighSlip > 0.
        && FullSlip > HighSlip && FullSlip > MediumSlip + 1. && FullSlip > 2. && FullSlip < 10.
        && Full->GetBoolField(TEXT("rear_tires_grounded")) && Full->GetNumberField(TEXT("inside_rear_wheelspin_m_s")) > .15
        && Full->GetNumberField(TEXT("outside_rear_slip_deg")) > Full->GetNumberField(TEXT("outside_front_slip_deg"))
        && Full->GetNumberField(TEXT("peak_exit_slip_deg")) < 8.
        && Full->GetNumberField(TEXT("last_above_1deg_s")) < 1.05
        && FMath::Abs(BodySlip) < 3.);
}

void ACarLabGameMode::TickHillClimbTest(ACarPawn* C)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->PlayerInput || !C->InputComponent)return;
    const TArray<UInputComponent*> Stack={C->InputComponent};
    auto Process=[&](){
        TGuardValue<bool> EnableDrivingInput(C->bTestMode,false);
        PC->PlayerInput->ProcessInputStack(Stack,GetWorld()->GetDeltaSeconds(),false);
    };
    auto Send=[&](const FKey& Key,EInputEvent Event,float Value){
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Value,1));
    };
    auto Tap=[&](const FKey& Key){
        Send(Key,IE_Pressed,1); Process();
        Send(Key,IE_Released,0); Process();
    };
    auto* Client=GetWorld()->GetGameViewport();
    auto* Viewport=Client ? Client->GetGameViewport() : nullptr;
    if (!Viewport) {
        bWroteReport=true;
        WriteLabTest(TestName,MakeShared<FJsonObject>(),false);
        return;
    }
    auto GearStick=[&](float Value) {
        CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_RightY,Value);
        Process();
    };
    auto Finish = [&](bool Pass, const TCHAR* Reason) {
        bWroteReport=true;
        WorkflowReference->SetStringField(TEXT("status"),Reason);
        if (!Pass) WorkflowReference->SetNumberField(TEXT("progress_at_failure_m"),C->Hill.DistanceM);
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Pass);
    };
    if (WorkflowStage==0) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->OpenGarage();
        Tap(EKeys::Gamepad_FaceButton_Top);
        if (!C->HillCourse) { Finish(false,TEXT("Stage failed to load")); return; }
        if (C->CameraBoom->TargetArmLength>625.f || C->CameraBoom->CameraLagMaxDistance>30.f ||
            !C->Movement()->GetUseAutoGears()) { Finish(false,TEXT("Chase camera or automatic start")); return; }
        WorkflowReference->SetBoolField(TEXT("xbox_garage_starts_stage"),true);
        Tap(EKeys::Gamepad_RightThumbstick);
        if (C->DriveView!=ECarDriveView::Cockpit || C->CameraBoom->TargetArmLength!=0 ||
            !C->CameraBoom->GetRelativeLocation().Equals(C->DriverEye())) { Finish(false,TEXT("Xbox cockpit shortcut")); return; }
        Tap(EKeys::One);
        if (C->DriveView!=ECarDriveView::Chase) { Finish(false,TEXT("Keyboard cockpit to chase")); return; }
        WorkflowReference->SetBoolField(TEXT("direct_cockpit_and_chase"),true);
        const ACarHillCourse* Course=C->HillCourse;
        const auto& Road=Course->Road;
        if (Road.Num()<2) { Finish(false,TEXT("Missing pavement route samples")); return; }
        if (Course->SplitStations!=TArray<double>{3020.,6210.,8090.,10292.} ||
            Course->SplitNames.Num()!=4) { Finish(false,TEXT("Missing timing landmarks")); return; }
        for (int32 GateIndex=0; GateIndex<4; ++GateIndex) {
            Tap(GateIndex%2==0 ? EKeys::F4 : EKeys::Gamepad_LeftThumbstick);
            const double Start=Course->SplitStations[GateIndex];
            const double End=GateIndex==3?Course->DistanceM:Course->SplitStations[GateIndex+1];
            if (C->Hill.PracticeGate!=GateIndex || !C->Hill.HoldingGrid ||
                C->Hill.DistanceM>=Start || C->Hill.DistanceM<Start-11.) {
                Finish(false,TEXT("Practice grid selection")); return;
            }
            FHillRun Practice=C->Hill;
            Practice.HoldingGrid=false;
            const double Step=Course->DistanceM/(Road.Num()-1);
            for (int32 I=Practice.Segment; I<Road.Num(); ++I)
                Practice.UpdatePosition(*Course,Road[I],.25);
            if (!Practice.Finished || Practice.DistanceM!=End || !Practice.Splits.IsEmpty() ||
                !FMath::IsNearlyEqual(Practice.Time,(End-Start)*.25/Step,.02)) {
                Finish(false,TEXT("Practice start or finish timing")); return;
            }
        }
        Tap(EKeys::R);
        if (C->Hill.Practicing() || C->Hill.Started ||
            !C->GetActorLocation().Equals(Course->Grid(0,C->HillGridOffsetCm()).GetLocation(),1.)) {
            Finish(false,TEXT("Return from practice")); return;
        }
        WorkflowReference->SetBoolField(TEXT("four_timed_practice_sectors"),true);
        // Hit a gate one quarter of the way through a long frame. Retracing
        // the road, crossing again or driving outside the posts must not score.
        const double Gate=Course->SplitStations[0];
        const FVector Center=Course->At(Gate);
        const FVector Forward=(Course->At(Gate+2)-Course->At(Gate-2)).GetSafeNormal();
        const FVector Sideways=FVector::CrossProduct(FVector::UpVector,Forward).GetSafeNormal();
        for (bool Miss : {false,true}) {
            FHillRun Test;
            Test.Segment=FMath::RoundToInt(Gate*(Road.Num()-1)/Course->DistanceM);
            Test.Started=true;
            Test.Time=100.;
            const FVector P=Center+(Miss?400.:0.)*Sideways;
            Test.UpdatePosition(*Course,P-100.*Forward,0.);
            Test.UpdatePosition(*Course,P+300.*Forward,.2);
            if (Miss) {
                Test.UpdatePosition(*Course,Course->At(Gate+16),1.);
                if (Test.Splits.Num()!=1 || Test.Splits[0]!=0.) { Finish(false,TEXT("Missed gate scored")); return; }
            } else {
                Test.UpdatePosition(*Course,P-100.*Forward,.2);
                Test.UpdatePosition(*Course,P+300.*Forward,.2);
                if (Test.Splits.Num()!=1 || !FMath::IsNearlyEqual(Test.Splits[0],100.05,1.e-6)) {
                    Finish(false,TEXT("Repeated gate or sub-frame split timing")); return;
                }
            }
        }
        WorkflowReference->SetBoolField(TEXT("split_crossing_miss_and_reverse"),true);
        // Independently identifiable landmarks on the baked Auto Road: the opening
        // left and the opposing switchbacks between 6.2 and 6.5 km.
        const auto& Notes=Course->PaceNotes;
        const int32 First=Course->PaceNoteAt(0.), Pair=Course->PaceNoteAt(6230.);
        if (!Notes.IsValidIndex(First) || Notes[First].Right || Notes[First].Bend!=EHillBend::Easy ||
            !Notes.IsValidIndex(Pair+1) || Notes[Pair].Right || Notes[Pair].Bend!=EHillBend::Hairpin ||
            !Notes[Pair+1].Right || Notes[Pair+1].Bend!=EHillBend::Hairpin || Notes[Pair].GuideKmh>=Notes[First].GuideKmh ||
            Notes[Pair].EntryM<=6230. || Notes[Pair+1].EntryM-Notes[Pair].ExitM>20. ||
            Course->PaceNoteAt(6300.)!=Pair || Course->PaceNoteAt(6360.)!=Pair+1 ||
            Course->PaceNoteAt(Course->DistanceM)!=Notes.Num()) {
            Finish(false,TEXT("Co-driver direction, severity, speed or route position")); return;
        }
        WorkflowReference->SetNumberField(TEXT("co_driver_bends"),Notes.Num());
        WorkflowReference->SetBoolField(TEXT("co_driver_linked_hairpins"),true);
        // Audit each label from the changes in the raw road bearing over its
        // own interval, independent of the smoothed curvature used to find it.
        const double StepM = Course->DistanceM/(Road.Num()-1);
        for (const FHillPaceNote& Note : Notes) {
            const int32 Begin = FMath::FloorToInt(Note.EntryM/StepM);
            const int32 End = FMath::Min(FMath::FloorToInt(Note.ExitM/StepM),Road.Num()-2);
            double HeadingChange = 0.;
            for (int32 I=Begin; I<End; ++I) {
                HeadingChange += FMath::FindDeltaAngleDegrees((Road[I+1]-Road[I]).Rotation().Yaw,
                    (Road[I+2]-Road[I+1]).Rotation().Yaw);
            }
            if ((Note.Right ? HeadingChange : -HeadingChange)<5.) {
                Finish(false,TEXT("Pace note disagrees with pavement heading")); return;
            }
        }
        // The opening right-left-right-left sequence includes a short reversal
        // around 280 m. Each call must cover the bend the driver is actually in.
        for (const double Station : {230.,280.,330.,385.,795.}) {
            const int32 N = Course->PaceNoteAt(Station);
            if (!Notes.IsValidIndex(N) || Notes[N].EntryM>Station || Notes[N].Right!=(Station==230. || Station==330.)) {
                Finish(false,TEXT("Missing or reversed opening bend")); return;
            }
        }
        // Leave the shoulder and rejoin beyond the normal frame search window.
        FHillRun Probe;
        Probe.Started = true; Probe.Segment = 110;
        Probe.UpdatePosition(*Course,Road[110],1./60.);
        for (int32 I=110; I<=129; ++I) {
            const FVector Side=FVector::CrossProduct(FVector::UpVector,Road[I+1]-Road[I]).GetSafeNormal();
            Probe.UpdatePosition(*Course,Road[I]+Side*1200.,1./60.);
        }
        const bool LeftRoad = Probe.OffRoad && FMath::Abs(Probe.DistanceM-440.)<1.;
        Probe.UpdatePosition(*Course,Road[130],1./60.);
        if (!LeftRoad || Probe.OffRoad || Probe.RejoinM.IsSet() || FMath::Abs(Probe.DistanceM-520.)>1.) {
            Finish(false,TEXT("Co-driver station did not reacquire the road")); return;
        }
        WorkflowReference->SetBoolField(TEXT("co_driver_rejoined_at_correct_station"),true);
        // Leave halfway through a sample, slide along the gravel past a split,
        // then drop beyond the pace-note corridor. Recovery must not advance the clock card.
        for (double Sign : {-1.,1.}) {
            C->Hill={};
            auto& Run=C->Hill;
            Run.Started=true;
            Run.HoldingGrid=false;
            Run.Time=80.;
            const double Exit=Gate-19.;
            Run.Segment=FMath::FloorToInt(Exit/StepM);
            auto Point=[&](double M,double Offset) {
                const auto Side=FVector::CrossProduct(FVector::UpVector,Course->At(M+1.)-Course->At(M-1.)).GetSafeNormal();
                Run.UpdatePosition(*Course,Course->At(M)+Sign*Offset*Side,.05);
            };
            Point(Exit-1.,205.);
            Point(Exit+1.,405.);
            for (double M=Exit+3.;M<Gate+20.;M+=2.) Point(M,450.);
            Point(Gate+20.,1200.);
            if (!Run.RejoinM.IsSet() || FMath::Abs(Run.RejoinM.GetValue()-Exit)>.25 || !Run.Splits.IsEmpty()) {
                Finish(false,TEXT("Lost the departure point or counted a bypassed split")); return;
            }
            const double Before=Run.Time;
            const double Saved=Run.RejoinM.GetValue();
            Tap(Sign>0 ? EKeys::Gamepad_DPad_Up : EKeys::F3);
            const FVector Location=Course->GetActorTransform().TransformPosition(Course->At(Saved)+FVector(0,0,15));
            if (!Run.HoldingRejoin || Run.OffRoad || Run.RejoinM.IsSet() || Run.DistanceM!=Saved ||
                !C->GetActorLocation().Equals(Location,1.) || C->GetVelocity().Size()>1. ||
                FVector::DotProduct(C->GetActorForwardVector(),Forward)<.95 || Run.Time!=Before+5. || Run.Recoveries!=1) {
                Finish(false,TEXT("Rejoin position, heading, speed or penalty")); return;
            }
            Tap(EKeys::Gamepad_DPad_Up);
            if (Run.Recoveries!=1) { Finish(false,TEXT("Repeated rejoin charge")); return; }
            for (double M=Exit+2.;M<Gate+4.;M+=2.) Point(M,0.);
            if (Run.Splits.Num()!=1 || Run.Splits[0]<Before+5.) { Finish(false,TEXT("Split after rejoin")); return; }
        }
        Tap(EKeys::R);
        WorkflowReference->SetBoolField(TEXT("rejoin_at_pavement_exit_both_sides"),true);
        WorkflowReference->SetBoolField(TEXT("rejoin_hold_penalty_and_split"),true);
        int32 Probes=0, Failures=0;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(HillAcceptance),false,C);
        TArray<double> GradeSteps;
        double MaxStep=0., MaxStepStation=0., MaxStepOffset=0.;
        // Follow five wheel paths across the crown. Use distance along each
        // path so that the inside radius of a hairpin does not bias the grade.
        for (double Offset : {-265.,-120.,0.,120.,265.}) {
            FVector PreviousHit=FVector::ZeroVector;
            double PreviousGrade=0.;
            int32 Consecutive=0;
            for (int32 Sample=0; Sample<=2*(Road.Num()-1); ++Sample) {
                const int32 I=FMath::Min(Sample/2,Road.Num()-2);
                const double T=Sample*.5-I;
                const FVector A=(Road[I+1]-Road[FMath::Max(0,I-1)]).GetSafeNormal2D();
                const FVector B=(Road[FMath::Min(I+2,Road.Num()-1)]-Road[I]).GetSafeNormal2D();
                const FVector Side=FVector::CrossProduct(FVector::UpVector,FMath::Lerp(A,B,T)).GetSafeNormal();
                const FVector At=Course->GetActorTransform().TransformPosition(FMath::Lerp(Road[I],Road[I+1],T)+Offset*Side);
                FHitResult Hit;
                const bool Found=GetWorld()->LineTraceSingleByChannel(Hit,At+FVector(0,0,100),At-FVector(0,0,100),ECC_WorldDynamic,Query);
                ++Probes;
                if (!Found || !Hit.GetActor()->ActorHasTag(TEXT("HillRoad")) || Hit.ImpactNormal.Z<.85) {
                    ++Failures; Consecutive=0; continue;
                }
                if (Consecutive>0) {
                    const FVector Span=Hit.ImpactPoint-PreviousHit;
                    const double Run=Span.Size2D();
                    if (Run<=UE_SMALL_NUMBER) { Finish(false,TEXT("Coincident pavement samples")); return; }
                    const double Grade=100.*Span.Z/Run;
                    if (Consecutive>1) {
                        const double Step=FMath::Abs(Grade-PreviousGrade);
                        GradeSteps.Add(Step);
                        if (Step>MaxStep) {
                            MaxStep=Step;
                            MaxStepStation=(Sample-1)*.5*Course->DistanceM/(Road.Num()-1);
                            MaxStepOffset=Offset*.01;
                        }
                    }
                    PreviousGrade=Grade;
                }
                PreviousHit=Hit.ImpactPoint;
                ++Consecutive;
            }
        }
        GradeSteps.Sort();
        if (GradeSteps.IsEmpty()) { Finish(false,TEXT("No continuous pavement probes")); return; }
        const double P95GradeStep=GradeSteps[FMath::FloorToInt(.95*(GradeSteps.Num()-1))];
        WorkflowReference->SetNumberField(TEXT("max_two_m_grade_step_pp"),MaxStep);
        WorkflowReference->SetNumberField(TEXT("max_grade_step_station_m"),MaxStepStation);
        WorkflowReference->SetNumberField(TEXT("max_grade_step_offset_m"),MaxStepOffset);
        WorkflowReference->SetNumberField(TEXT("p95_two_m_grade_step_pp"),P95GradeStep);
        WorkflowReference->SetNumberField(TEXT("road_probes"),Probes);
        WorkflowReference->SetNumberField(TEXT("road_probe_failures"),Failures);
        WorkflowReference->SetNumberField(TEXT("climb_m"),(Road.Last().Z-Road[0].Z)*.01);
        if (Failures || Course->DistanceM<11900) { Finish(false,TEXT("Pavement collision or route length")); return; }
        if (MaxStep>2.1 || P95GradeStep>.40) { Finish(false,TEXT("Abrupt change in pavement grade")); return; }
        WorkflowStage=1;
    }

    if (!C->HillCourse) { Finish(false,TEXT("Course unloaded during drive")); return; }
    if (WorkflowStage==1 && Elapsed<3) return;
    if (WorkflowStage==1 && !WorkflowReference->HasField(TEXT("grid_hold"))) {
        const bool Held=!C->Hill.Started && C->Hill.Time==0 && C->GetVelocity().Size()<12;
        WorkflowReference->SetBoolField(TEXT("grid_hold"),Held);
        if (!Held) { Finish(false,TEXT("Grid hold failed")); return; }
        GearStick(CarGamepadTest::StickForward);
        GearStick(0.f);
        if (!C->Movement()->GetUseAutoGears() || C->Movement()->GetCurrentGear()!=1) {
            Finish(false,TEXT("Downshift at grid selected neutral or manual")); return;
        }
        Tap(EKeys::Gamepad_DPad_Down);
        GearStick(CarGamepadTest::StickForward);
        GearStick(0.f);
        if (C->Movement()->GetUseAutoGears() || C->Movement()->GetTargetGear()!=1 ||
            C->bControllerMenuOpen || !C->Hill.HoldingGrid) {
            Finish(false,TEXT("Sequential selection or first gear stick guard")); return;
        }
        WorkflowReference->SetBoolField(TEXT("sequential_grid_first_gear_guard"),true);
    }
    if (Elapsed>1800 || Elapsed-TimingWait>35) { Finish(false,TEXT("Test car stalled")); return; }
    if (C->Hill.DistanceM>LastHillMilestone+10) {
        TimingWait=Elapsed;
        LastHillMilestone=C->Hill.DistanceM;
    }
    if (WorkflowStage==1 && C->Hill.DistanceM>5 && !WorkflowReference->HasField(TEXT("upshift_time"))) {
        GearStick(CarGamepadTest::StickBack);
        GearStick(0.f);
        GearStick(CarGamepadTest::StickBack); // A second pull during the shift cannot skip a gear.
        if (C->bControllerMenuOpen || C->Movement()->GetUseAutoGears() || C->Movement()->GetTargetGear()!=2) {
            Finish(false,TEXT("Xbox shift did not request second gear")); return;
        }
        WorkflowReference->SetNumberField(TEXT("upshift_time"),Elapsed);
    }
    double ShiftTime;
    if (WorkflowStage==1 && WorkflowReference->TryGetNumberField(TEXT("upshift_time"),ShiftTime)
        && !WorkflowReference->HasField(TEXT("downshift_time")) && Elapsed>ShiftTime+.5) {
        if (C->Movement()->GetCurrentGear()!=2) { Finish(false,TEXT("Second gear did not engage")); return; }
        GearStick(.65f*CarGamepadTest::StickBack);
        GearStick(CarGamepadTest::StickBack);
        if (C->Movement()->GetTargetGear()!=2) { Finish(false,TEXT("Held stick repeated shift")); return; }
        GearStick(0.f);
        GearStick(CarGamepadTest::StickForward);
        GearStick(0.f);
        if (C->bControllerMenuOpen || C->Movement()->GetTargetGear()!=1) { Finish(false,TEXT("Stick downshift")); return; }
        WorkflowReference->SetNumberField(TEXT("downshift_time"),Elapsed);
    }
    if (WorkflowStage==1 && WorkflowReference->TryGetNumberField(TEXT("downshift_time"),ShiftTime) &&
        !WorkflowReference->HasField(TEXT("quick_shift_time")) && Elapsed>ShiftTime+.5 && C->Hill.DistanceM>20) {
        if (C->Movement()->GetCurrentGear()!=1 || C->Movement()->GetUseAutoGears()) { Finish(false,TEXT("Manual first gear")); return; }
        WorkflowReference->SetBoolField(TEXT("viewport_right_stick_shift_and_hold_in_motion"),true);
        Tap(EKeys::Gamepad_DPad_Down);
        if (!C->Movement()->GetUseAutoGears()) { Finish(false,TEXT("Return to automatic")); return; }
        GearStick(CarGamepadTest::StickBack);
        GearStick(0.f);
        if (C->Movement()->GetUseAutoGears() || C->Movement()->GetTargetGear()!=2 || C->bHillSequential) {
            Finish(false,TEXT("Temporary manual shift changed the saved launch mode")); return;
        }
        WorkflowReference->SetNumberField(TEXT("quick_shift_time"),Elapsed);
    }
    if (WorkflowStage==1 && WorkflowReference->TryGetNumberField(TEXT("quick_shift_time"),ShiftTime) && Elapsed>ShiftTime+1.) {
        if (C->Movement()->GetCurrentGear()!=2) { Finish(false,TEXT("Right stick upshift")); return; }
        Tap(EKeys::LeftBracket);
        if (C->Movement()->GetTargetGear()!=1) { Finish(false,TEXT("Keyboard downshift")); return; }
        Tap(EKeys::Backslash);
        if (!C->Movement()->GetUseAutoGears()) { Finish(false,TEXT("Keyboard automatic")); return; }
        WorkflowReference->SetBoolField(TEXT("manual_up_down_and_auto_in_motion"),true);
        const auto Before=C->Hill;
        Tap(EKeys::Gamepad_RightShoulder);
        Tap(EKeys::Gamepad_DPad_Up);
        Tap(EKeys::F4);
        if (!C->bControllerMenuOpen || C->Hill.Time!=Before.Time) { Finish(false,TEXT("Menu navigation triggered recovery")); return; }
        Tap(EKeys::Gamepad_FaceButton_Right);
        Tap(EKeys::Gamepad_DPad_Up);
        if (!C->Hill.Started || C->Hill.Recoveries!=1 || !FMath::IsNearlyEqual(C->Hill.Time,Before.Time+5.) ||
            !C->GetActorLocation().Equals(C->HillCourse->Grid(Before.Segment).GetLocation(),1.)) {
            Finish(false,TEXT("Xbox road recovery")); return;
        }
        Tap(EKeys::Gamepad_FaceButton_Left);
        if (C->Hill.Time!=0 || C->Hill.Recoveries || !C->Hill.Splits.IsEmpty() || C->Hill.Started || C->bReverse || !C->Hill.HoldingGrid) { Finish(false,TEXT("Restart state")); return; }
        WorkflowReference->SetBoolField(TEXT("recovery_and_restart"),true);
        Tap(EKeys::Gamepad_Special_Right);
        if (!C->bSetupOpen || C->HillCourse) { Finish(false,TEXT("Xbox Menu did not return to garage")); return; }
        Tap(EKeys::Gamepad_FaceButton_Top);
        if (!C->HillCourse) { Finish(false,TEXT("Could not re-enter the hill climb")); return; }
        WorkflowReference->SetBoolField(TEXT("xbox_return_to_garage"),true);
        LastHillMilestone=0;
        WorkflowStage=2;
    }
    if (C->Hill.Finished) {
        const auto& Record=C->HillBest;
        if (!C->Hill.NewBest || !Record.Valid(*C->HillCourse) || Record.Times.Last()!=C->Hill.Time) {
            Finish(false,TEXT("Incomplete timing card")); return;
        }
        const FString Scratch=FPaths::ProjectSavedDir()/TEXT("Tests")/FGuid::NewGuid().ToString();
        FHillRecord Reload;
        const bool Persisted=Record.Save(*C->HillCourse,Scratch) && Reload.Load(*C->HillCourse,Scratch)
            && Record.Times==Reload.Times;
        TArray<uint8> Bytes;
        bool CorruptRejected=false;
        if (Persisted && FFileHelper::LoadFileToArray(Bytes,*Scratch) && Bytes.Num()>10) {
            Bytes[10]^=1;
            CorruptRejected=FFileHelper::SaveArrayToFile(Bytes,*Scratch) && !Reload.Load(*C->HillCourse,Scratch);
        }
        IFileManager::Get().Delete(*Scratch);
        if (!Persisted || !CorruptRejected) { Finish(false,TEXT("Best time storage")); return; }
        for (int32 N=0;N<C->Hill.Splits.Num();++N)
            WorkflowReference->SetNumberField(C->HillCourse->SplitNames[N],C->Hill.Splits[N]);
        WorkflowReference->SetBoolField(TEXT("best_reloaded_and_corruption_rejected"),true);
        WorkflowReference->SetNumberField(TEXT("finish_time_s"),C->Hill.Time);
        WorkflowReference->SetNumberField(TEXT("finish_distance_m"),C->Hill.DistanceM);
        WorkflowReference->SetBoolField(TEXT("summit_on_simulated_xbox_axes"),true);
        C->MenuAction(TEXT("MenuPad"));
        const auto& Wheels=C->Movement()->Wheels;
        const bool Pad=!C->HillCourse&&!C->bOnCircuit&&!C->bSetupOpen && Wheels.Num()==4
            && FMath::IsNearlyEqual(Wheels[0]->FrictionForceMultiplier,C->TireGrip)
            && FMath::IsNearlyEqual(Wheels[2]->FrictionForceMultiplier,C->TireGrip)
            && FMath::IsNearlyEqual(Wheels[2]->MaxBrakeTorque,C->RearBrakeTorqueNm)
            && !Wheels[0]->bTractionControlEnabled && !Wheels[2]->bTractionControlEnabled
            && Wheels[0]->LateralSlipGraph.GetRichCurveConst()->IsEmpty()
            && Wheels[2]->LateralSlipGraph.GetRichCurveConst()->IsEmpty()
            && FMath::IsNearlyEqual(C->Movement()->DifferentialSetup.FrontRearSplit, .5f)
            && C->Movement()->ThrottleInputRate.InputCurveFunction == EInputFunctionType::LinearFunction
            && FMath::IsNearlyEqual(C->Movement()->ThrottleInputRate.RiseRate,
                GetDefault<UChaosWheeledVehicleMovementComponent>()->ThrottleInputRate.RiseRate)
            && FMath::IsNearlyEqual(C->Movement()->SteeringInputRate.RiseRate,
                GetDefault<UChaosWheeledVehicleMovementComponent>()->SteeringInputRate.RiseRate)
            && FMath::IsNearlyEqual(C->Movement()->SteeringInputRate.FallRate,
                GetDefault<UChaosWheeledVehicleMovementComponent>()->SteeringInputRate.FallRate)
            && FMath::IsNearlyEqual(C->Movement()->BrakeInputRate.RiseRate,
                GetDefault<UChaosWheeledVehicleMovementComponent>()->BrakeInputRate.RiseRate);
        WorkflowReference->SetBoolField(TEXT("restored_facility_tires_and_brakes"),Pad);
        C->OpenGarage();
        Finish(Pad && C->bSetupOpen,TEXT("Driven from Toll House to summit"));
        return;
    }
    // A conservative acceptance driver uses the same steering, torque and brake
    // inputs as the player. Only its initial grid placement and recovery are scripted.
    const auto& Course=*C->HillCourse;
    const auto& Road=Course.Road;
    const int32 I=C->Hill.Segment, Last=Road.Num()-1;
    const int32 Look=FMath::Min(I+2,Last);
    FVector Target=Road[Look];
    if (Look==Last) Target+=500*(Road.Last()-Road[Last-1]).GetSafeNormal();
    const FVector Aim=C->GetActorTransform().InverseTransformPosition(Course.GetActorTransform().TransformPosition(Target))*.01;
    const float Speed=C->Movement()->GetForwardSpeed()*.01f;
    const float SteeringScale=C->Movement()->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(Speed*2.23694f);
    const float Angle=FMath::RadiansToDegrees(FMath::Atan2(2.*2.675*Aim.Y,FMath::Max(1.,Aim.SizeSquared2D())));
    const FVector Far=Road[FMath::Min(I+7,Last)]-Road[Look];
    const FVector Near=Road[Look]-Road[I];
    const double Bend=Far.IsNearlyZero()?0.:FMath::Acos(FMath::Clamp(FVector::DotProduct(Near.GetSafeNormal(),Far.GetSafeNormal()),-1.,1.));
    // Slow down for the second shift sequence so first is below redline.
    const bool QuickShift=WorkflowStage==1 && WorkflowReference->HasField(TEXT("quick_shift_time"));
    const float TargetSpeed=QuickShift ? 9.f : FMath::Clamp(17.f-12.f*float(Bend),6.f,17.f);
    const float Steer=FMath::Clamp(Angle/FMath::Max(1.f,C->MaxSteeringDeg*SteeringScale),-1.f,1.f);
    FInputAxisProperties Axis;
    PC->PlayerInput->GetAxisProperties(EKeys::Gamepad_LeftX,Axis);
    const float Stick=FMath::Sign(Steer)*FMath::Lerp(Axis.DeadZone,1.f,FMath::Abs(Steer));
    Send(EKeys::Gamepad_RightTriggerAxis,IE_Axis,FMath::Clamp((TargetSpeed-Speed)*.32f+.14f,0.f,1.f));
    Send(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,FMath::Clamp((Speed-TargetSpeed-.4f)*.3f,0.f,1.f));
    const bool HoldingBack=WorkflowStage==1 && WorkflowReference->HasField(TEXT("upshift_time"))
        && !WorkflowReference->HasField(TEXT("downshift_time"));
    CarGamepadTest::SendAxis(*Viewport,EKeys::Gamepad_RightY,HoldingBack ? CarGamepadTest::StickBack : 0.f);
    Send(EKeys::Gamepad_LeftX,IE_Axis,Stick);
    Process();
}
