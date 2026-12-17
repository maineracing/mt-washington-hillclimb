// Surface Lab replaces only its own site. The normal Dirt Pad uses its original mesh.
using namespace SurfaceLab;
FRandomStream Seed(3628);
const auto* Loose=Gravel->GetPhysicalMaterial();
if(!Loose || !FMath::IsNearlyEqual(Loose->Friction,.34f,.001f) || !FMath::IsNearlyEqual(Soil->Friction,.23f,.001f)){
    GarageMessage=TEXT("Review changed surface coefficients");
    Candidate->Destroy(); return;
}
// One continuous collision surface. The colored overlay carries no collision
// so that crossing a material boundary cannot add a suspension impulse.
FRallyMesh Floor;
for(int X=-260;X<=260;X+=10){
    for(int Y=-200;Y<=200;Y+=10)Floor.Vertex(FVector(X,Y,0),FColor(65,58,41));
    Floor.Connect(41);
}
Floor.Install(Candidate,Gravel,true,Gravel->GetPhysicalMaterial());
auto* Aggregate=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Pond/M_LoopTrack.M_LoopTrack"));
auto* Paving=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/VehicleLab/HillClimb/M_Pavement.M_Pavement"));
for(int L=0;L<Count;++L){
    const double Line=Center(L);
    for(int Edge:{-1,1}){
        FRallyMesh Top;
        // Only the transition and patchy lanes vary along X. Keep the
        // collision floor independent of the decorative mesh resolution.
        const int Step=L<11?490:1;
        for(int X=-245;X<=245;X+=Step){
            for(int J=0;J<=18;++J){
                const double A=(Edge<0?J-18:J)*.5;
                const auto Mix=At(X,Line+A+Edge*.001);
                const float Rut=FMath::Exp(-FMath::Square((FMath::Abs(A)-.83)/.46));
                // The loop shader reads darkening, aggregate, soil and shade.
                const float Shade=Seed.FRandRange(.91f,1.f)*(1.f-.16f*Rut)*(1.f-.57f*Mix.Wet);
                const FLinearColor Fields(.74f*Mix.Paved,.28f*Mix.Gravel(),Mix.Soil,Shade);
                Top.Vertex(FVector(X,Line+A,.016),Fields.ToFColor(false));
            }
            Top.Connect(19);
        }
        const bool SolidPaving=L!=11 && At(0,Line+Edge).Paved==1.f;
        Top.Install(Candidate,SolidPaving && Paving?Paving:Aggregate?Aggregate:Gravel,false);
        for(int X=-230;X<=230;X+=10){
            const FColor Stripe=X==-200?FColor(40,238,166):X==-100?Orange:Chalk;
            Marks.Box(FVector(X,Line+Edge*8.7,.034),FRotator::ZeroRotator,FVector(5,.14,.015),Stripe);
            if(X%20==0){
                Marks.Box(FVector(X,Line+Edge*7.6,.034),FRotator::ZeroRotator,FVector(.18,1.7,.015),Stripe);
                const float Height=X%100==0?1.35f:.64f;
                Marks.Box(FVector(X,Line+Edge*9.4,Height*.5),FRotator::ZeroRotator,FVector(.14,.14,Height),Black);
                Marks.Box(FVector(X,Line+Edge*9.4,Height-.1),FRotator::ZeroRotator,FVector(.16,.16,.18),X%100==0?Orange:Chalk);
            }
        }
    }
    for(int X:{-196,-100,0,100,200})for(int Side:{-1,1})
        Marks.Box(FVector(X,Line+Side*4.5,.035),FRotator::ZeroRotator,FVector(.28,5,.018),X==-196?FColor(40,238,166):Orange);
}
