// Headless regression through the same garage and setup actions as a driver.
if(!WorkflowReference)WorkflowReference=MakeShared<FJsonObject>();
auto& Checks=*WorkflowReference;
auto Check=[&](const TCHAR* Key,bool Ok){
    Checks.SetBoolField(Key,Ok);
    if(!Ok)Checks.SetBoolField(TEXT("failure"),true);
};
auto* Drive=C->Movement();
auto& Engine=Drive->EngineSetup;
auto& Box=Drive->TransmissionSetup;
auto CheckPower=[&](const TCHAR* Name,float Target){
    // Sample a copy so the live Chaos setup stays immutable.
    auto Copy=Engine;
    const auto& Motor=Copy.GetPhysicsEngineConfig();
    float Peak=0.f;
    for(float RPM=Motor.EngineIdleRPM;RPM<Motor.MaxRPM;RPM+=1.f) {
        const float Nm=Motor.TorqueCurve.GetValue(RPM,Motor.MaxRPM,Motor.MaxTorque);
        Peak=FMath::Max(Peak,Nm*RPM/7120.91f);
    }
    Checks.SetNumberField(Name,Peak);
    return FMath::Abs(Peak-Target)<1.f;
};
// Let the rebuilt vehicle publish its current wheel radii before sampling.
if(WorkflowStage==2 && Elapsed<.20f)return;
switch(WorkflowStage++){
case 0:
    C->OpenGarage();
    C->VehicleMassKg=1137;
    C->GarageAction(TEXT("HillProfile"));
    Check(TEXT("rally_defaults"),C->RoadCar==ERoadCar::Rally && C->VehicleMassKg==1280 && C->TireType==ECarTire::Dirt);
    C->DriveTrack();
    break;
case 1:
    Check(TEXT("rally_engine"),Engine.MaxTorque==460 && CheckPower(TEXT("rally_curve_hp"),360) && Drive->Mass==1280);
    C->OpenGarage();
    C->QuickPage=ACarPawn::EQuickPage::Setups;
    C->QuickKey(EKeys::C);
    C->QuickPage=ACarPawn::EQuickPage::Closed;
    C->DriveTrack();
    break;
case 2: {
    Check(TEXT("street_engine"),CheckPower(TEXT("street_curve_hp"),271) && FMath::Abs(Engine.GetTorqueFromRPM(2000)-349.8f)<.1f &&
        FMath::Abs(Engine.GetTorqueFromRPM(5200)-349.8f)<.1f && Box.ForwardGearRatios.Num()==6 &&
        Box.FinalRatio==4.111f && Drive->DifferentialSetup.FrontRearSplit==.5f);
    const auto* Front=Drive->WheelSetups[0].WheelClass.GetDefaultObject();
    const auto* Rear=Drive->WheelSetups[2].WheelClass.GetDefaultObject();
    const float Radius=Drive->Wheels[0]->GetWheelRadius();
    Checks.SetNumberField(TEXT("solver_radius_cm"),Radius);
    Check(TEXT("street_physics"),FMath::Abs(Radius-32.165f)<.01f && Front->WheelWidth==23.5f &&
        Front->bABSEnabled && Rear->bTractionControlEnabled);
    Check(TEXT("street_chassis"),Drive->Mass==1510 && C->TireType==ECarTire::Street &&
        Drive->Wheels[0]->SuspensionMaxRaise==9.f && Drive->Wheels[0]->WheelWidth==23.5f && Drive->Wheels[0]->bABSEnabled && Drive->Wheels[2]->bTractionControlEnabled);
    Checks.SetObjectField(TEXT("street_setup"),C->SetupJson());
    C->OpenGarage();
    C->GarageAction(TEXT("HillProfile"));
    Check(TEXT("lab_restored"),!C->bRaceHill && C->VehicleMassKg==1137);
    C->GarageAction(TEXT("HillProfile"));
    C->DriveTrack();
    break;
}
case 3: {
    Check(TEXT("midnight_restored"),Engine.MaxTorque==922 && Engine.MaxRPM==9500 && Drive->Wheels[0]->WheelWidth==28 &&
        Box.FinalRatio==4.44f && Drive->Mass==1137);
    const auto Saved=Checks.GetObjectField(TEXT("street_setup"));
    Check(TEXT("setup_difference"),C->DescribeSetupDifferences(C->SetupJson(),Saved).Contains(TEXT("Car")));
    Check(TEXT("reload"),C->LoadSetupJson(Saved));
    break;
}
default: {
    Check(TEXT("street_reloaded"),Drive->Mass==1510 && C->RoadCar==ERoadCar::Street && Engine.MaxRPM==6200);
    auto Bad=C->SetupJson();
    Bad->SetStringField(TEXT("car"),TEXT("unknown"));
    Check(TEXT("reject_unknown"),!C->LoadSetupJson(Bad) && C->RoadCar==ERoadCar::Street);
    bWroteReport=true;
    WriteLabTest(TestName,WorkflowReference.ToSharedRef(),!Checks.HasField(TEXT("failure")));
    break;
}
}
