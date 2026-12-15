#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "ProceduralMeshComponent.h"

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

    // Vertex-coloured boxes for gates and course markings.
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

    UProceduralMeshComponent* Install(AActor* Owner,UMaterialInterface* Material,bool Collision=true,UPhysicalMaterial* Surface=nullptr)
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
        return Mesh;
    }
};
