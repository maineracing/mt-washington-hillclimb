// Only called by the unattended rally_stage test. The normal game never reads this file.
// One stage test per process. The approach uses the same linear steering curve as WinWheel.
if(FParse::Param(FCommandLine::Get(),TEXT("MortonRun"))){
    struct FScript{
        TArray<FVector> Samples;
        double Gate=1110,Speed=31.5,Lead=15,Gain=1,Offset=0,Gas=.3,Brake=0,Start=-1;
        bool Load(){
            TArray<FString> Lines;
            if(!FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectSavedDir()/TEXT("driver.csv"))))return false;
            TArray<FVector> Parsed;
            for(const auto& Line:Lines){
                TArray<FString> Values;
                if(Line.ParseIntoArray(Values,TEXT(","),false)!=3)return false;
                FVector Value;
                for(int I=0;I<3;++I){
                    if(!Values[I].IsNumeric())return false;
                    Value[I]=FCString::Atod(*Values[I]);
                    if(!FMath::IsFinite(Value[I]))return false;
                }
                Parsed.Add(Value);
            }
            if(Parsed.Num()<5)return false;
            Samples=MoveTemp(Parsed);
            Gate=Samples[0].X;Speed=Samples[0].Y;Lead=Samples[0].Z;
            Gain=Samples[1].X;Offset=Samples[1].Y;Gas=Samples[1].Z;
            return true;
        }
    };
    static FScript Script;
    if(Script.Samples.IsEmpty() && !Script.Load()){Finish(false);return;}
    auto* Move=C->Movement();
    Move->SteeringInputRate.InputCurveFunction=EInputFunctionType::LinearFunction;
    if(!FMath::IsFinite(Elapsed) || (Script.Start>=0 && Elapsed<Script.Start)){Finish(false);return;}
    if(Elapsed<1.)return;
    if(WorkflowStage==1){
        WorkflowStage=2;
        double Roll=0;
        FParse::Value(FCommandLine::Get(),TEXT("RollKph="),Roll);
        if(Roll>0.){
            C->Hill.HoldingRejoin=false;
            C->Hill.HoldingGrid=false;
            Move->SetBrakeInput(0.f);
            Move->SetTargetGear(Roll>70.?2:1,true);
            C->GetMesh()->SetPhysicsLinearVelocity(C->GetActorForwardVector()*(FMath::Min(Roll,120.)/0.036));
        }
    }
    const double Speed=Move->GetForwardSpeed()*.01;
    // The selected recording remains in second during the full reversal.
    // Match that gear with the standard manual shift before reaching the gate.
    if(WorkflowStage==2 && Speed>20. && FParse::Param(FCommandLine::Get(),TEXT("RecordedGear"))){
        Move->SetUseAutomaticGears(false);
        Move->SetTargetGear(2,false);
        WorkflowStage=3;
    }
    if(Script.Start<0 && Station>=Script.Gate){
        Script.Start=Elapsed;
        Report.SetNumberField(TEXT("start_time"),Elapsed);
        Report.SetNumberField(TEXT("gate_speed"),Speed*3.6);
        Report.SetNumberField(TEXT("gate_station"),Station);
    }
    if(Elapsed>18.){Finish(false);return;}
    if(Script.Start>=0){
        const int Index=FMath::RoundToInt((Elapsed-Script.Start)*30.)+2;
        if(Index>=Script.Samples.Num()){Report.SetNumberField(TEXT("end_m"),Station);Finish(FMath::Abs(Report.GetNumberField(TEXT("gate_station"))-Script.Gate)<2. && AITestMaxError<150.);return;}
        const FVector U=Script.Samples[Index];
        if(U.X>=0){
            C->SetControls(U.X,U.Y,U.Z);
            return;
        }
    }
    const bool Approach=Script.Start<0;
    const double Ahead=Station+(Approach?Script.Lead:16.);
    const FVector Right=FVector::CrossProduct(FVector::UpVector,Course.At(Ahead+1)-Course.At(Ahead-1)).GetSafeNormal();
    const FVector Goal=Course.At(Ahead)+Right*(Approach?Script.Offset*100.:0.);
    const FVector Aim=C->GetActorTransform().InverseTransformPosition(Course.GetActorTransform().TransformPosition(Goal))*.01;
    const double Scale=Move->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(Speed*2.23694);
    const double Angle=FMath::RadiansToDegrees(FMath::Atan2(5.35*Aim.Y,FMath::Max(1.,Aim.SizeSquared2D())));
    const double Demand=(Approach?Script.Gas:0.)+.48*((Approach?Script.Speed:18.)-Speed);
    double Power=.95, Damping=0., Trim=0.;
    FParse::Value(FCommandLine::Get(),TEXT("ApproachPower="),Power);
    FParse::Value(FCommandLine::Get(),TEXT("ApproachDamping="),Damping);
    FParse::Value(FCommandLine::Get(),TEXT("ApproachTrim="),Trim);
    const double Correction=Approach?(Trim-Damping*C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z):0.;
    C->SetControls(FMath::Clamp(Demand,0.,Power),FMath::Clamp(-Demand*.45,0.,.4),
                   Correction+(Approach?Script.Gain:1.)*Angle/FMath::Max(1.,Scale*C->MaxSteeringDeg));
    return;
}
