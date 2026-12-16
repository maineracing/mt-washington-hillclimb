// Apply the same grip and response law as the flat lab, before the
// pre-existing Mini Rally wear and the axle-specific balance corrections.
if(BendMap){
    const auto CenterPatch=BendMap->Find(Ground.ImpactPoint);
    const float BaseMu=Ground.PhysMaterial.IsValid()?Ground.PhysMaterial->Friction:0.f;
    if(CenterPatch.Valid && BaseMu>0.f){
        const auto& TW=Wheels[I];
        const FVector TreadOffset=VehicleState.VehicleWorldTransform.TransformVectorNoScale(
            FRotator(0,TW.SteeringAngle,0).RotateVector(FVector(0,TW.Setup().WheelWidth/3.f,0)));
        SurfaceLab::FPatch BlendPatch{};
        for(float J:{-1.f,0.f,1.f}){
            const auto Sample=J==0?CenterPatch:BendMap->Find(Ground.ImpactPoint+J*TreadOffset);
            const auto Part=SurfaceLab::Patch(Sample.Valid?Sample.Mix:SurfaceLab::FMix{0,1,0},TireType,float(VehicleState.ForwardSpeed));
            BlendPatch.Grip+=Part.Grip/3.f; BlendPatch.Response+=Part.Response/3.f;
        }
        SurfaceScale[I]=BlendPatch.Grip/BaseMu;
        TireResponse[I]=BlendPatch.Response;
        SurfaceName[I]=CornerRoad::Tag(CenterPatch.Mix);
    }
}
