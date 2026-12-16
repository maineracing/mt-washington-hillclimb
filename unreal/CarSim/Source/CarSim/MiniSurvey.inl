// Station-locked survey. Use the same camera and test clock for both passes.
if (FParse::Param(FCommandLine::Get(),TEXT("ForestSurvey"))) {
    const auto* Loop=C->CircuitRoute();
    auto At=[&](double M){return Loop->GetLocationAtDistanceAlongSpline(M*100.,ESplineCoordinateSpace::World);};
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if (PC->GetHUD()) PC->GetHUD()->bShowHUD=false;
    constexpr double Stations[]={48., 195., 432., 775.};
    constexpr int32 Frames=90;
    const int32 Frame=WorkflowStage++;
    const int32 Shot=Frame/Frames;
    if (Shot>=UE_ARRAY_COUNT(Stations)) { bWroteReport=true; WriteLabTest(TestName,WorkflowReference.ToSharedRef(),true); return; }
    if (Frame%Frames==0) {
        const double S=Stations[Shot];
        const FVector Eye=At(S)+FVector(0,0,132.);
        const FVector Ahead=At(S+16.)+FVector(0,0,32.);
        auto* Cam=GetWorld()->SpawnActor<ACameraActor>(Eye,
            (Ahead-Eye).Rotation());
        Cam->GetCameraComponent()->FieldOfView=78.f;
        Cam->GetCameraComponent()->bConstrainAspectRatio=false;
        PC->SetViewTarget(Cam);
        UE_LOG(LogTemp,Display,TEXT("Survey %.0f %s %s"),S,*Cam->GetActorLocation().ToString(),*Cam->GetActorRotation().ToString());
    }
    if (Frame%Frames==Frames-10)
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("forest-%04d.png"),int32(Stations[Shot])),false,false);
    return;
}
