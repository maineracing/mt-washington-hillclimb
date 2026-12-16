if(FParse::Param(FCommandLine::Get(),TEXT("CornerTrace"))){
    const auto& ActiveMap=CornerRoad::Site(C->OnRally());
    if(ActiveMap){
        const auto Mid=ActiveMap->Find(C->GetActorLocation());
        const auto Ahead=ActiveMap->Find(C->Movement()->GetWheelState(0).ContactPoint);
        const auto Behind=ActiveMap->Find(C->Movement()->GetWheelState(2).ContactPoint);
        if(Ahead.Valid && Behind.Valid && FMath::Abs(Ahead.Mix.Soil-Behind.Mix.Soil)>.02f)
            WorkflowReference->SetBoolField(TEXT("different_axles"),true);
        WorkflowReference->SetNumberField(TEXT("bends"),ActiveMap->Peaks.Num());
        if(Mid.Valid && Mid.S>20 && FParse::Param(FCommandLine::Get(),TEXT("BendPhoto"))){
            if(!bPreviewRequested && (Mid.Mix.Wet>.10f || Mid.Mix.Soil>.32f || Mid.S>450.)){
                FScreenshotRequest::RequestScreenshot(TEXT("curve.png"),true,false);
                bPreviewRequested=true;
                AIFirstLap=Elapsed;
            }
            if(bPreviewRequested && Elapsed>AIFirstLap+.55f){
                bWroteReport=true; WriteLabTest(TestName,WorkflowReference.ToSharedRef(),true);return;
            }
        }
    }
}
