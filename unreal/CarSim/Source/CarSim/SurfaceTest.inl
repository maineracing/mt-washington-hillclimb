// Controlled rolling brake applications. Hold the approach velocity while
// the wheels spin up, then release the fixture entirely before measurement.
if(!WorkflowReference)WorkflowReference=MakeShared<FJsonObject>();
auto& Result=*WorkflowReference;
const int Run=WorkflowStage/4,Phase=WorkflowStage%4;
const int L=Run/3;
const bool Preview=FParse::Param(FCommandLine::Get(),TEXT("MixPreview"));
auto End=[&](bool Passed){
    bWroteReport=true;
    Result.SetNumberField(TEXT("stage"),WorkflowStage);
    WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
};
auto* M=C->Movement();
if(TestName==TEXT("surfacecross")){
    using namespace SurfaceLab;
    if(WorkflowStage==0){
        C->OpenGarage();
        C->OpenTracks();
        C->QuickAction(TEXT("QuickSurface"));
        if(!C->bSurfaceSite || C->SurfaceLane!=0){End(false);return;}
        C->PreviousSurface();
        if(C->SurfaceLane!=Count-1){End(false);return;}
        C->NextSurface();
        if(C->SurfaceLane!=0){End(false);return;}
        C->TireType=ECarTire::Street;
        C->CycleSurfaceTire();
        if(C->TireType!=ECarTire::Dirt){End(false);return;}
        const auto G=Patch(At(0,Center(1)),C->TireType,1200);
        const auto S=Patch(At(0,Center(2)),C->TireType,1200);
        for(int J=3;J<=5;++J){
            const auto Mix=Patch(At(0,Center(J)),C->TireType,1200);
            if(!FMath::IsNearlyEqual(Mix.Grip,FMath::Lerp(G.Grip,S.Grip,(J-2)*.25f),1.e-5f) ||
               !FMath::IsNearlyEqual(Mix.Response,FMath::Lerp(G.Response,S.Response,(J-2)*.25f),1.e-5f)){End(false);return;}
        }
        const FVector Border=Origin+FVector(0,Center(9)*100.,0);
        const auto Middle=Tread(Border,FVector(0,9.33,0),C->TireType,1200);
        const auto Left=Patch(At(0,Center(9)-1),C->TireType,1200);
        const auto Right=Patch(At(0,Center(9)+1),C->TireType,1200);
        if(!FMath::IsNearlyEqual(Middle.Grip,(Left.Grip+2.f*Right.Grip)/3.f,1.e-5f)){End(false);return;}
        Result.SetNumberField(TEXT("straddling_grip"),Middle.Grip);
        Result.SetNumberField(TEXT("gravel_dirt_tire"),G.Grip);
        Result.SetNumberField(TEXT("soil_dirt_tire"),S.Grip);
        C->SurfaceLane=11; C->StartDirtPad(false,true);
        Elapsed=0;WorkflowStage=1;return;
    }
    const FVector Spot=Local(C->GetActorLocation());
    if(Elapsed>22 || FMath::Abs(Spot.Y-Center(11))>6){End(false);return;}
    const float Speed=M->GetForwardSpeed()*.01f;
    C->SetControls(Elapsed<.7f?0.f:FMath::Clamp((17.f-Speed)*.28f,0.f,.85f),0,0);
    if(Elapsed<.7f)return;
    if(M->GetWheelState(0).bInContact && M->GetWheelState(2).bInContact){
        const auto A=FromWorld(M->GetWheelState(0).ContactPoint);
        const auto B=FromWorld(M->GetWheelState(2).ContactPoint);
        if(FCString::Strcmp(A.Label(),B.Label())!=0)
            Result.SetBoolField(FString(TEXT("axle_change_"))+B.Label()+TEXT("_")+A.Label(),true);
    }
    if(Spot.X > -45){
        const bool OK=Result.HasField(TEXT("axle_change_paved_gravel")) && Result.HasField(TEXT("axle_change_gravel_soil"))
            && Result.HasField(TEXT("axle_change_soil_wet_gravel"));
        C->DriveWinterPad();
        End(OK && C->OnSnow() && !C->bSurfaceSite);
    }
    return;
}
if(Phase==0){
    C->bRaceHill=true;
    C->DirtBalance=EDirtBalance::Sport;
    C->TireType=Preview?ECarTire::Dirt:ECarTire(Run%3);
    C->SurfaceLane=Preview?9:L;
    C->StartDirtPad(false,true);
    if(!C->bSurfaceSite || !C->bDirtPad || !C->DirtSite){End(false);return;}
    Elapsed=0; ++WorkflowStage; return;
}
if(Elapsed>15){End(false);return;}
const FVector Here=C->GetActorLocation();
const double V=C->GetMesh()->GetPhysicsLinearVelocity().Size2D()*.01;
if(Preview){
    C->SetControls(Elapsed>.8f?.36f:0.f,0,0);
    if(Elapsed>2.9f && Phase==1){
        FScreenshotRequest::RequestScreenshot(TEXT("surface-lab.png"),true,false);
        ++WorkflowStage;
    }
    if(Elapsed>3.6f)End(true);
    return;
}
const FString Key=FString::Printf(TEXT("%02d_%s"),L+1,CarTires::Name(C->TireType));
const bool Launch=TestName==TEXT("surfacepower");
const bool Turn=TestName==TEXT("surfaceturn");
if(Launch || Turn){
    if(Phase==1){
        C->SetControls(0,0,0);
        if(Elapsed<.65f)return;
        if(Turn && Elapsed<1.65f){C->GetMesh()->SetPhysicsLinearVelocity(FVector(1450,0,0));return;}
        StartYaw=C->GetActorRotation().Yaw;
        DriveStart=Here;
        TurnSlipSum=0;TurnSampleTime=0;AIPeakSlipDeg=0;
        Result.SetNumberField(Key+TEXT("_entry_m_s"),V);
        Elapsed=0; ++WorkflowStage;
    }
    C->SetControls(Launch?.85f:0.f,0,Turn?.32f:0.f);
    if(Elapsed>0){
        for(int I=0;I<4;++I){
            const auto& Wheel=M->GetWheelState(I);
            if(!Wheel.bIsValid || !Wheel.bInContact || SurfaceLab::Lane(SurfaceLab::Local(Wheel.ContactPoint).Y)!=L){
                End(false);return;
            }
            TurnSlipSum+=.25*FMath::Abs(Wheel.SlipMagnitude)*.01*D;
            AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,float(FMath::Abs(FMath::RadiansToDegrees(Wheel.SlipAngle))));
        }
        TurnSampleTime+=D;
    }
    if(Elapsed+.0001f<(Launch?2.5f:.8f))return;
    Result.SetNumberField(Key+TEXT("_s"),TurnSampleTime);
    Result.SetNumberField(Key+TEXT("_speed_kmh"),V*3.6);
    Result.SetNumberField(Key+TEXT("_yaw"),FRotator::NormalizeAxis(C->GetActorRotation().Yaw-StartYaw));
    Result.SetNumberField(Key+TEXT("_offset_m"),(Here.Y-DriveStart.Y)*.01);
    Result.SetNumberField(Key+TEXT("_slip_deg"),AIPeakSlipDeg);
    Result.SetNumberField(Key+TEXT("_slip_m_s"),TurnSlipSum/FMath::Max(.001,TurnSampleTime));
    WorkflowStage=(Run+1)*4;
    if(Run+1==3*SurfaceLab::Count)End(true);
    return;
}
if(Phase==1){
    C->SetControls(0,0,0);
    if(Elapsed<.65f)return;
    if(Elapsed<1.65f){C->GetMesh()->SetPhysicsLinearVelocity(FVector(1450,0,0));return;}
    C->SetControls(0,1,0);
    DriveStart=Here;
    BrakeStartSpeed=V;
    StartYaw=C->GetActorRotation().Yaw;
    if(V<12.f){End(false);return;}
    ++WorkflowStage;
    return;
}
C->SetControls(0,1,0);
const double Step=FVector::Dist2D(Here,DriveStart)*.01;
const double Threshold=Phase==2?10.:2.;
const bool Cross=V<=Threshold;
const double Fraction=Cross?FMath::Clamp((BrakeStartSpeed-Threshold)/FMath::Max(1.e-6,BrakeStartSpeed-V),0.,1.):1.;
if(Phase==2 && Cross){
    TurnTravelM=Step*(1.-Fraction);
    TurnSampleTime=D*(1.-Fraction);
    TurnSlipSum=TurnWheelspinSum=0;
    TurnYaw=0; AIPeakSlipDeg=0;
    ++WorkflowStage;
}else if(Phase==3){
    TurnTravelM+=Step*Fraction;
    TurnSampleTime+=D*Fraction;
    const float Yaw=FRotator::NormalizeAxis(C->GetActorRotation().Yaw-StartYaw);
    if(FMath::Abs(Yaw)>FMath::Abs(TurnYaw))TurnYaw=Yaw;
    for(int I=0;I<4;++I){
        const auto& Wheel=M->GetWheelState(I);
        if(!Wheel.bInContact || !Wheel.bIsValid){End(false);return;}
        const auto Point=SurfaceLab::Local(Wheel.ContactPoint);
        if(SurfaceLab::Lane(Point.Y)!=L){End(false);return;}
        const auto Patch=SurfaceLab::At(Point.X,Point.Y);
        if(!Result.HasField(Key+TEXT("_contact")+FString::FromInt(I)))
            Result.SetStringField(Key+TEXT("_contact")+FString::FromInt(I),Patch.Label());
        TurnSlipSum+=.25*FMath::Abs(Wheel.SlipMagnitude)*.01*D*Fraction;
        TurnWheelspinSum+=.25*D*Fraction;
        AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,float(FMath::Abs(FMath::RadiansToDegrees(Wheel.SlipAngle))));
    }
    if(Cross){
        Result.SetNumberField(Key+TEXT("_m"),TurnTravelM);
        Result.SetNumberField(Key+TEXT("_s"),TurnSampleTime);
        Result.SetNumberField(Key+TEXT("_yaw"),TurnYaw);
        Result.SetNumberField(Key+TEXT("_slip_m_s"),TurnSlipSum/FMath::Max(1.e-6,TurnWheelspinSum));
        Result.SetNumberField(Key+TEXT("_slip_deg"),AIPeakSlipDeg);
        if(TurnTravelM<=0 || TurnSampleTime<=0){End(false);return;}
        ++WorkflowStage;
        if(Run+1==3*SurfaceLab::Count){
            C->DriveDirtPad();
            End(C->bDirtPad && !C->bSurfaceSite && !C->OnSnow());
            return;
        }
    }
}
BrakeStartSpeed=V; DriveStart=Here;

