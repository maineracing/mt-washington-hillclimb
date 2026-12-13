#include "CarLab.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "EngineUtils.h"

bool ACarPawn::VerifySmoothBumpGeometry(const TSharedPtr<FJsonObject>& Config,FString& Reason,TSharedPtr<FJsonObject>* Audit) const{
    auto Fail=[&](const FString& Text){Reason=Text;return false;};
    FString Profile;double Segments=0,Depth=0;
    if(!Config->TryGetStringField(TEXT("profile"),Profile)||Profile!=TEXT("raised_cosine_v1")||!Config->TryGetNumberField(TEXT("collision_segments"),Segments)||Segments<16||Segments>128||Segments!=FMath::FloorToDouble(Segments)||int32(Segments)%2||!Config->TryGetNumberField(TEXT("collision_floor_depth_m"),Depth)||!FMath::IsFinite(Depth)||Depth<=0||Depth>1)return Fail(TEXT("Smooth profile definition is unsupported."));
    const int32 N=int32(Segments);Depth*=100;
    bool Spatial=false;Config->TryGetBoolField(TEXT("spatial_collision_study"),Spatial);
    TArray<TSharedPtr<FJsonValue>> Audits;
    const auto& Bumps=Config->GetArrayField(TEXT("bumps"));
    for(int32 Index=0;Index<3;++Index){
        const auto B=Bumps[Index]->AsObject();const double L=B->GetNumberField(TEXT("length_m"))*100,W=B->GetNumberField(TEXT("width_m"))*100,H=B->GetNumberField(TEXT("height_m"))*100;
        const FVector Location(B->GetNumberField(TEXT("center_x_m"))*100,Config->GetNumberField(TEXT("lane_center_y_m"))*100,0);
        double MaxVertexError=0,MaxRayLinearError=0,MaxRayAnalyticError=0;int32 RayCount=0;
        auto Z=[&](double I){return H*.5*(1-FMath::Cos(2*PI*I/N));};
        const FName Tag(*FString::Printf(TEXT("VehicleLabSmoothBump_%d"),Index));int32 Matches=0;
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)if(It->ActorHasTag(Tag)){
            ++Matches;auto* C=It->GetStaticMeshComponent();const FString Path=Spatial?FString::Printf(TEXT("/Game/VehicleLab/Track/Spatial/Segments%d/SM_SmoothBump_%d.SM_SmoothBump_%d"),N,Index,Index):FString::Printf(TEXT("/Game/VehicleLab/Track/SM_SmoothBump_%d.SM_SmoothBump_%d"),Index,Index);
            if(!C||!C->GetStaticMesh()||C->GetStaticMesh()->GetPathName()!=Path||!C->GetComponentLocation().Equals(Location,.01)||!C->GetComponentScale().Equals(FVector::OneVector,1.e-6)||!C->GetComponentRotation().IsNearlyZero(.001)||C->GetCollisionEnabled()!=ECollisionEnabled::QueryAndPhysics||C->GetCollisionResponseToChannel(ECC_Vehicle)!=ECR_Block||C->GetCollisionResponseToChannel(ECC_WorldDynamic)!=ECR_Block)return Fail(TEXT("Smooth collision asset, placement or response differs from the course."));
            const auto* Body=C->GetStaticMesh()->GetBodySetup();
            if(!Body||Body->CollisionTraceFlag==CTF_UseComplexAsSimple||Body->AggGeom.ConvexElems.Num()!=N||Body->AggGeom.GetElementCount()!=N)return Fail(TEXT("Smooth collision must retain every declared convex prism."));
            TSet<int32> Seen;
            for(const auto& Hull:Body->AggGeom.ConvexElems){
                TArray<FVector> Actual;double MinX=1.e9;
                for(const auto& V:Hull.VertexData){const FVector P=Hull.GetTransform().TransformPosition(V);Actual.Add(P);MinX=FMath::Min(MinX,P.X);}
                const int32 I=FMath::RoundToInt((MinX+L/2)*N/L);
                if(I<0||I>=N||Seen.Contains(I)||Actual.Num()!=8)return Fail(TEXT("Smooth collision prism topology differs from the profile."));
                Seen.Add(I);TArray<FVector> Expected;
                for(int32 End=0;End<2;++End)for(int32 Side:{-1,1})for(int32 Top=0;Top<2;++Top)Expected.Add(FVector(-L/2+L*(I+End)/N,Side*W/2,Top?Z(I+End):-Depth));
                for(const auto& P:Expected){double Nearest=1.e9;for(const auto& V:Actual)Nearest=FMath::Min(Nearest,FVector::Distance(P,V));MaxVertexError=FMath::Max(MaxVertexError,Nearest);if(Nearest>.01)return Fail(TEXT("Actual convex vertices differ from the smooth-road definition."));}
            }
            // Query the same simple collision representation used by raycast
            // wheels, across the center and both wheel-width regions.
            FCollisionQueryParams Query(SCENE_QUERY_STAT(SmoothRoadAudit),false);
            for(int32 I=0;I<2*N;++I)for(double Y:{-W/4,0.,W/4}){
                const double U=(I+.5)/2,Lower=FMath::FloorToDouble(U),Height=FMath::Lerp(Z(Lower),Z(Lower+1),U-Lower);
                const FVector P=Location+FVector(-L/2+L*U/N,Y,0);FHitResult Hit;
                if(!C->LineTraceComponent(Hit,P+FVector(0,0,H+100),P-FVector(0,0,Depth+10),Query)||FMath::Abs(Hit.ImpactPoint.Z-Height)>.02)return Fail(TEXT("Simple-collision ray heights differ from the declared linear profile."));
                ++RayCount;MaxRayLinearError=FMath::Max(MaxRayLinearError,FMath::Abs(Hit.ImpactPoint.Z-Height));MaxRayAnalyticError=FMath::Max(MaxRayAnalyticError,FMath::Abs(Hit.ImpactPoint.Z-Z(U)));
            }
        }
        if(Matches!=1)return Fail(TEXT("Smooth obstacles are missing or duplicated. Build the smooth lane."));
        auto Item=MakeShared<FJsonObject>();Item->SetNumberField(TEXT("bump_index"),Index);Item->SetNumberField(TEXT("convex_hulls"),N);Item->SetNumberField(TEXT("expected_vertex_count"),8*N);Item->SetNumberField(TEXT("ray_count"),RayCount);Item->SetNumberField(TEXT("max_vertex_error_m"),MaxVertexError/100);Item->SetNumberField(TEXT("max_ray_linear_error_m"),MaxRayLinearError/100);Item->SetNumberField(TEXT("max_ray_analytic_error_m"),MaxRayAnalyticError/100);Item->SetNumberField(TEXT("analytic_chord_error_bound_m"),H/100*PI*PI/(4*N*N));Audits.Add(MakeShared<FJsonValueObject>(Item));
    }
    if(Audit){*Audit=MakeShared<FJsonObject>();(*Audit)->SetStringField(TEXT("method"),TEXT("all_convex_vertices_and_quarter_segment_simple_rays_v1"));(*Audit)->SetStringField(TEXT("wheel_trace_channel"),TEXT("WorldDynamic"));(*Audit)->SetStringField(TEXT("wheel_trace_response"),TEXT("Block"));(*Audit)->SetNumberField(TEXT("segments"),N);(*Audit)->SetBoolField(TEXT("spatial_study"),Spatial);(*Audit)->SetArrayField(TEXT("bumps"),Audits);}
    Reason=TEXT("Smooth convex vertices and simple-collision heights verified.");return true;
}
