#include "CarLab.h"
#include "Midnight2026.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Dom/JsonObject.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"

namespace
{
constexpr double LineStep = 4.; // metres

bool FixedPlanner()
{
    static const bool Fixed=FParse::Param(FCommandLine::Get(),TEXT("HillFixedPlanner"));
    return Fixed;
}

bool PreviousLine()
{
    static const bool Previous=FParse::Param(FCommandLine::Get(),TEXT("HillBaseLine"));
    return Previous || FixedPlanner();
}

bool PreviousDriver()
{
    static const bool Previous=FParse::Param(FCommandLine::Get(),TEXT("HillBaseDriver"))
        || FParse::Param(FCommandLine::Get(),TEXT("HillBaseLimits"));
    return PreviousLine() || Previous;
}

bool FastEntry()
{
    static const bool Disabled=FParse::Param(FCommandLine::Get(),TEXT("HillBaseFast")) ||
        FParse::Param(FCommandLine::Get(),TEXT("HillBaseCommit"));
    return !Disabled && !PreviousDriver();
}

// Only the automated line driver uses these corrections. Historical
// comparisons keep their exact steering and speed plans.
bool RotationDriver()
{
    static const bool Disabled=FParse::Param(FCommandLine::Get(),TEXT("HillBaseRotation")) ||
        FParse::Param(FCommandLine::Get(),TEXT("HillBaseFast"));
    return !Disabled && FastEntry();
}

constexpr float CoastMS=.30f;
float AccelerationLead()
{
    static const bool Disabled=FParse::Param(FCommandLine::Get(),TEXT("HillNoLead"));
    return Disabled || PreviousDriver() ? 0.f : .095f;
}

FVector FollowLine(const TArray<FVector>& Points, double Station)
{
    const double I = FMath::Clamp(Station / LineStep, 0., double(Points.Num()-1));
    const int32 A = FMath::Min(FMath::FloorToInt(I), Points.Num()-2);
    return FMath::Lerp(Points[A], Points[A+1], I-A);
}
}

// Plan entirely from the baked road before moving. Smooth changes in heading
// while constraining every node to its own cross section of the pavement.
bool ACarLabGameMode::PlanHillLine(const ACarHillCourse& Course, const FString& PlanPath)
{
    constexpr double Lat=10., Brake=8.;
    WorkflowReference->SetNumberField(TEXT("driver_coast_m_s"),PreviousDriver() ? 0.f : CoastMS);
    WorkflowReference->SetNumberField(TEXT("driver_accel_lead"),AccelerationLead());
    const double Reserve=FixedPlanner() ? 0. : .5;
    WorkflowReference->SetNumberField(TEXT("aero_credit"),Reserve);
    const bool OldLimits=PreviousLine() || FParse::Param(FCommandLine::Get(),TEXT("HillBaseLimits"));
    // Look across multiple sections so a single short kink doesn't dictate
    // the exit speed. Use the same span on either side of each line node.
    const int32 Span=OldLimits ? 2 : 3;
    const double Extra=OldLimits ? 0. : 1.2;
    const double Width=FParse::Param(FCommandLine::Get(),TEXT("LineCenter")) ? 0. : PreviousLine() ? .70 : 1.;
    WorkflowReference->SetNumberField(TEXT("curvature_span_m"),Span*LineStep);
    WorkflowReference->SetNumberField(TEXT("tight_extra_m_s2"),Extra);
    WorkflowReference->SetNumberField(TEXT("steering_preview_s"),FixedPlanner() ? .57 : PreviousLine() ? .50 : .40);
    WorkflowReference->SetNumberField(TEXT("lateral_target_m_s2"),Lat);
    WorkflowReference->SetNumberField(TEXT("braking_target_m_s2"),Brake);
    const int32 Last = FMath::CeilToInt(Course.DistanceM / LineStep);
    TArray<FVector> Center, Right;
    for (int32 I=0; I<=Last; ++I) {
        const double S = I*LineStep;
        Center.Add(Course.At(S));
        const FVector Forward=(Course.At(S+3.)-Course.At(S-3.)).GetSafeNormal2D();
        Right.Add(FVector(-Forward.Y,Forward.X,0));
    }
    const bool Original=Width!=1. || FParse::Param(FCommandLine::Get(),TEXT("HillBaseSectors")) ||
        FParse::Param(FCommandLine::Get(),TEXT("HillBaseGeometry"));
    const double Wide=Original ? 0. : .60;
    // Look for medium-radius apexes that open onto a straight. Keep the
    // usual margin in linked tight turns. Blend the extra pavement across
    // both the entry and exit so the envelope itself has no abrupt step.
    TArray<double> Corridor, Curvature;
    Corridor.Init(0.,Last+1);
    Curvature.Init(0.,Last+1);
    for (int32 I=3; I<=Last-3; ++I) {
        const FVector In=Center[I]-Center[I-3], Out=Center[I+3]-Center[I];
        Curvature[I]=(In.GetSafeNormal2D()-Out.GetSafeNormal2D()).Size()*200./(In.Size2D()+Out.Size2D());
    }
    for (int32 I=20; I<=Last-21; ++I) {
        const double K=Curvature[I];
        if (K<.014 || K>.025 || K<Curvature[I-1] || K<Curvature[I+1]) continue;
        double Entry=0., Exit=0.;
        for (int32 J=6; J<=17; ++J) Entry=FMath::Max(Entry,Curvature[I-J]);
        for (int32 J=8; J<=18; ++J) Exit=FMath::Max(Exit,Curvature[I+J]);
        // Require a sustained turn across 40 m. A short kink in an S can
        // have high peak curvature but little net heading change.
        const FVector Approach=(Center[I-3]-Center[I-7]).GetSafeNormal2D();
        const FVector Departure=(Center[I+7]-Center[I+3]).GetSafeNormal2D();
        const double Turn=FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Approach,Departure)));
        const double Margin=Wide*FMath::SmoothStep(20.,24.,Turn)*
            (1.-FMath::SmoothStep(.016,.020,Entry))*(1.-FMath::SmoothStep(.006,.008,Exit));
        for (int32 J=-16; J<=16; ++J)
            Corridor[I+J]=FMath::Max(Corridor[I+J],Margin*(1.-FMath::SmoothStep(6.,16.,double(FMath::Abs(J)))));
    }
    WorkflowReference->SetNumberField(TEXT("line_half_width_m"),Width+Wide);
    HillLine=Center;
    // Projected gradient descent on the squared second differences. Starting
    // with wider stencils lets linked corners share a single smooth approach.
    for (int32 Step : {4,2,1}) {
        for (int32 Pass=0; Pass<100; ++Pass) {
            for (int32 I=2*Step; I<=Last-2*Step; ++I) {
                const FVector Target=((HillLine[I-Step]+HillLine[I+Step])*4.-
                    HillLine[I-2*Step]-HillLine[I+2*Step])/6.;
                const double Limit=100.*(Width+Corridor[I])*FMath::Min(1.,I/10.);
                const double D=FMath::Clamp(FVector::DotProduct(Target-Center[I],Right[I]),-Limit,Limit);
                HillLine[I]=Center[I]+Right[I]*D;
            }
        }
    }
    // Work back from each curve, leaving extra braking room when already
    // turning. Store squared speed so interpolation preserves deceleration.
    const bool Review=!Original && !FParse::Param(FCommandLine::Get(),TEXT("HillBaseReview"));
    const double OpenTurn=Review ? .8 : 0.;
    const double Sustained=Review && !FParse::Param(FCommandLine::Get(),TEXT("HillOpenOnly")) ? 2.4 : 0.;
    WorkflowReference->SetNumberField(TEXT("opening_extra_m_s2"),OpenTurn);
    WorkflowReference->SetNumberField(TEXT("sustained_reserve_m_s2"),Sustained);
    // Signed heading change per metre of course, averaged across the same
    // 12 m spans as the revised speed plan. Reversals cancel in the sum.
    TArray<double> HeadingRate;
    HeadingRate.Init(0.,Last+1);
    for (int32 I=3; I<=Last-3; ++I) {
        const FVector In=HillLine[I]-HillLine[I-3], Out=HillLine[I+3]-HillLine[I];
        HeadingRate[I]=FMath::Atan2(FVector::CrossProduct(In,Out).Z,In.X*Out.X+In.Y*Out.Y)/(3.*LineStep);
    }
    const double Opening=Review && FastEntry() ? 3.0 : 0.;
    const double Sweep=Review && FastEntry() ? .8 : 0.;
    WorkflowReference->SetNumberField(TEXT("entry_opening_m_s2"),Opening);
    WorkflowReference->SetNumberField(TEXT("entry_sweep_m_s2"),Sweep);
    const bool Departure=Review && RotationDriver() &&
        !FParse::Param(FCommandLine::Get(),TEXT("HillBaseDeparture"));
    const double ReleaseBonus=Departure ? 1.2 : 0.;
    const double HoldReserve=Departure ? 1.4 : 0.;
    WorkflowReference->SetBoolField(TEXT("rotation_driver"),RotationDriver());
    WorkflowReference->SetNumberField(TEXT("release_bonus_m_s2"),ReleaseBonus);
    WorkflowReference->SetNumberField(TEXT("hold_reserve_m_s2"),HoldReserve);
    TArray<double> LocalLimits;
    LocalLimits.Init(3600.,Last+1);
    HillLimits.Init(60.*60.,Last+1);
    for (int32 I=Last-1; I>=0; --I) {
        const int32 A=FMath::Max(0,I-Span), B=FMath::Min(Last,I+Span);
        const FVector In=HillLine[I]-HillLine[A], Out=HillLine[B]-HillLine[I];
        const double K=I==0 ? 0. : (In.GetSafeNormal2D()-Out.GetSafeNormal2D()).Size()*200./(In.Size2D()+Out.Size2D());
        const double Room=FVector::Dist2D(HillLine[I+1],HillLine[I])*.01;
        // Fixed planning assumptions across hardware variants. Solve v² k =
        // a0 (1 + credit * downforce / weight) and limit the extra demand.
        const double Height=Course.GetActorTransform().TransformPosition(Center[I]).Z*.01;
        const double Gain=.5*Midnight2026::Density(Height)*3.2*Reserve/(1120.*9.80665);
        // Accumulate the previous 80 m and next 12 m of turning. Leave
        // more margin when holding a long arc up a steep grade. Exclude
        // tight hairpins and let short opening turns use a little more pace.
        double Arc=0., Peak=0.;
        for (int32 J=FMath::Max(0,I-20); J<=FMath::Min(Last,I+3); ++J) {
            Arc+=HeadingRate[J]*LineStep;
            Peak=FMath::Max(Peak,FMath::Abs(HeadingRate[J]));
        }
        const double Grade=(Center[B].Z-Center[A].Z)/(100.*LineStep*(B-A));
        const double Hold=FMath::SmoothStep(1.15,1.45,FMath::Abs(Arc))*
            (1.-FMath::SmoothStep(.023,.027,Peak))*FMath::SmoothStep(.06,.12,Grade);
        // Judge the opening bend over +/-16 m. A pointwise curvature
        // threshold can create a false lift on each side of a single apex.
        // The corridor check excludes tight turns and sustained arcs.
        double LocalPeak=0.;
        for (int32 J=FMath::Max(0,I-4); J<=FMath::Min(Last,I+4); ++J)
            LocalPeak=FMath::Max(LocalPeak,FMath::Abs(HeadingRate[J]));
        // Compare curvature 20 m ahead to the local peak. Keep a reserve
        // on long arcs and free it as the steering can unwind on the exit.
        const double Remaining=FMath::Abs(HeadingRate[FMath::Min(Last,I+5)])/FMath::Max(.001,LocalPeak);
        const double Clear=1.-FMath::SmoothStep(.55,.80,Remaining);
        const double RoomFactor=FMath::SmoothStep(.30,.60,Corridor[I])*FMath::SmoothStep(.006,.009,K);
        const double Lateral=Lat+RoomFactor*FMath::Lerp(-HoldReserve,ReleaseBonus,Clear)
            +Extra*FMath::SmoothStep(.009,.024,K)*(1.-FMath::SmoothStep(.026,.044,K))
            +OpenTurn*FMath::SmoothStep(.30,.60,Corridor[I])*FMath::SmoothStep(.005,.009,K)
            -Sustained*Hold
            +RoomFactor*FMath::Lerp(Sweep,Opening,FMath::SmoothStep(.010,.013,LocalPeak));
        const double Limit=FMath::Min(1.24*Lateral/FMath::Max(K,.0001),Lateral/FMath::Max(K-Lateral*Gain,.0001));
        LocalLimits[I]=FMath::Min(3600.,Limit);
        const double Demand=FMath::Clamp(HillLimits[I+1]/Limit,0.,1.);
        const double Decel=Brake*FMath::Sqrt(1.-.62*Demand*Demand);
        HillLimits[I]=FMath::Min3(HillLimits[I], Limit,HillLimits[I+1]+2.*Decel*Room);
    }
    FString Plan=TEXT("station_m,x_m,y_m,z_m,line_x_m,line_y_m,line_offset_m,corner_kmh,planned_kmh,corridor_m\n");
    for (int32 I=0; I<=Last; ++I) {
        const double Offset=FVector::DotProduct(HillLine[I]-Center[I],Right[I])*.01;
        Plan.Appendf(TEXT("%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.5f\n"),
            FMath::Min(double(Course.DistanceM),I*LineStep),Center[I].X*.01,Center[I].Y*.01,Center[I].Z*.01,
            HillLine[I].X*.01,HillLine[I].Y*.01,Offset,FMath::Sqrt(LocalLimits[I])*3.6,FMath::Sqrt(HillLimits[I])*3.6,
            (Width+Corridor[I])*FMath::Min(1.,I/10.));
    }
    return FFileHelper::SaveStringToFile(Plan,*PlanPath,
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

// Exercise the actual timed start under full power. Follow the road by
// steering only. The reference clock begins at the line, not pedal application.
void ACarLabGameMode::TickHillCalibrationTest(ACarPawn* C)
{
    const bool Bumps = TestName==TEXT("hill_ride_smooth") || TestName==TEXT("hill_ride_sharp");
    const bool Line = TestName==TEXT("hill_line") || TestName==TEXT("hill_ride");
    const bool Full = Line || TestName==TEXT("hill_pace");
    const bool Flat = TestName==TEXT("hill_launch");
    const bool Spool = TestName==TEXT("hill_spool_short") || TestName==TEXT("hill_spool_long");
    if (!WorkflowReference) {
        WorkflowReference=MakeShared<FJsonObject>();
        C->DriveHillClimb();
        if (Flat || Bumps || Spool) {
            DriveStart=Bumps ? FVector(500,TestName==TEXT("hill_ride_smooth") ? 8000 : 6000,15) : FVector(-5500,4500,15);
            C->SetActorLocationAndRotation(DriveStart,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            if (Spool) {
                C->Hill.HoldingGrid=false;
                C->Movement()->SetUseAutomaticGears(false);
                C->Movement()->SetTargetGear(3,true);
            }
        }
        Elapsed=0;
    }
    auto Finish=[&](bool OK) {
        bWroteReport=true;
        WorkflowReference->SetStringField(TEXT("telemetry_csv"),FPaths::ConvertRelativePathToFull(C->TelemetryPath));
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),OK);
    };
    if (!C->HillCourse || Elapsed>(Full ? 800.f : Bumps ? 25.f : 12.f)) { Finish(false); return; }
    if (Elapsed<1.5f) return;
    auto* M=C->Movement();
    const auto& Run=C->Hill;
    const float Speed=M->GetForwardSpeed()*.01f;
    if (Spool) {
        // Isolate pedal response from gear changes on the level test lane.
        if (!WorkflowStage) {
            C->GetMesh()->SetPhysicsLinearVelocity(FVector(2400,0,0));
            C->GetMesh()->WakeAllRigidBodies();
            LastHillMilestone=Elapsed;
            WorkflowStage=1;
        }
        const float T=Elapsed-LastHillMilestone;
        const float Lift=TestName==TEXT("hill_spool_short") ? .20f : 1.f;
        const float Return=T-.80f-Lift;
        C->SetControls(T<.80f ? .85f : Return<0.f ? 0.f : Return<.40f ? .45f : 1.f,0.f,0.f);
        if (Return>=.90f) {
            WorkflowReference->SetNumberField(TEXT("lift_s"),Lift);
            WorkflowReference->SetNumberField(TEXT("speed_kmh"),Speed*3.6);
            Finish(C->IsRaceHill() && M->GetCurrentGear()==3 && !M->GetUseAutoGears() && Speed>24.f &&
                FMath::Abs(C->GetActorLocation().Y-DriveStart.Y)<100.);
        }
        return;
    }
    if (Bumps) {
        const float Error=30.f/3.6f-Speed;
        C->SetControls(.15f+.22f*Error,-.35f*Error,0.f);
        const FVector P=C->GetActorLocation();
        if (P.X>=8400.) {
            WorkflowReference->SetNumberField(TEXT("x_m"),P.X*.01);
            WorkflowReference->SetNumberField(TEXT("speed_kmh"),Speed*3.6);
            Finish(C->IsRaceHill() && FMath::Abs(P.Y-DriveStart.Y)<100 && FMath::Abs(Error)<1.);
        }
        return;
    }
    const auto& Course=*C->HillCourse;
    if (Line && HillLine.IsEmpty() && !PlanHillLine(Course,C->TelemetryPath+TEXT(".plan.csv"))) {
        Finish(false);
        return;
    }
    // At speed use a shorter tracking horizon and oppose excess yaw rate.
    // Controls still pass through normal pedal, steering and tire limits.
    // Extend the low-speed lookahead by 60 ms, including at the minimum
    // look distance (use 14 m/s as the representative hairpin speed).
    const double PreviewChange=Line && RotationDriver() ? .06 : 0.;
    const double NearPreview=PreviousLine() ? .57 : .52+PreviewChange;
    const double Ahead=FixedPlanner() ? .57 : PreviousLine() ? .50 : .40;
    const double Damping=FixedPlanner() ? 0. : .10;
    const double Weight=FMath::SmoothStep(18.,36.,double(Speed));
    const double Look=Run.DistanceM+FMath::Max(8.+PreviewChange*14.,
        Speed*(Line ? FMath::Lerp(NearPreview,Ahead,Weight) : Full ? .56 : .64));
    FVector Target=Line ? FollowLine(HillLine,Look) : Course.At(Look);
    if (Look>Course.DistanceM)
        Target+=(Look-Course.DistanceM)*100.*(Target-Course.At(Course.DistanceM-6)).GetSafeNormal();
    const FVector Aim=C->GetActorTransform().InverseTransformPosition(Course.GetActorTransform().TransformPosition(Target))*.01;
    const float Scale=M->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(Speed*2.23694f);
    double Side=Aim.Y;
    if (Line && Weight>0. && Damping>0.) {
        const double S=Run.DistanceM;
        const FVector Mid=FollowLine(HillLine,S);
        const FVector In=Mid-FollowLine(HillLine,S-10.), Out=FollowLine(HillLine,S+10.)-Mid;
        const double Turn=FMath::Atan2(FVector::CrossProduct(In,Out).Z,In.X*Out.X+In.Y*Out.Y);
        const double Rate=C->GetMesh()->GetPhysicsAngularVelocityInRadians().Z;
        Side-=Weight*Damping*Aim.X*(Rate-Turn*Speed*.1);
        if (!PreviousLine()) {
            // Compensate for understeer using signed lateral acceleration
            // from the next two 10 m heading changes. Side is in metres.
            const FVector Exit=FollowLine(HillLine,S+20.)-FollowLine(HillLine,S+10.);
            const double Next=FMath::Atan2(FVector::CrossProduct(Out,Exit).Z,Out.X*Exit.X+Out.Y*Exit.Y);
            Side+=Weight*.025*Speed*Speed*.05*(Turn+Next);
            if (RotationDriver()) {
                // Anticipate the change in lateral demand across the next
                // 10 m. Cap the correction at the current turn magnitude
                // so it cannot anticipate a whole opposite bend at once.
                const double Demand=Speed*Speed*.1;
                const double Gate=FMath::SmoothStep(8.,14.,Demand*FMath::Abs(Turn));
                const double Delta=FMath::Clamp(Next-Turn,-FMath::Abs(Turn),FMath::Abs(Turn));
                const double Lead=Turn*Delta>0. ? .14 : .10;
                Side+=Weight*Gate*Demand*(.02*Turn+Delta*Lead);
            }
        }
    }
    const float Angle=FMath::RadiansToDegrees(FMath::Atan2(5.35*Side,FMath::Max(1.,Aim.SizeSquared2D())));
    // Invert the squared Chaos input so this represents a road-wheel angle.
    const float Steer=FMath::Sign(Angle)*FMath::Sqrt(FMath::Abs(Angle)/FMath::Max(1.f,C->MaxSteeringDeg*Scale));
    if (Full) {
        // Both drivers operate the pedals and steering without reading the reference.
        float Goal=55.f;
        const double PreviewIndex=(Run.DistanceM+.35*Speed)/LineStep;
        if (Line) {
            const double I=FMath::Clamp(PreviewIndex,0.,double(HillLimits.Num()-1));
            const int32 A=FMath::Min(FMath::FloorToInt(I),HillLimits.Num()-2);
            Goal=FMath::Sqrt(FMath::Lerp(HillLimits[A],HillLimits[A+1],I-A));
            C->TargetSpeedKmh=Goal*3.6f;
        } else {
            for (int Offset=0; Offset<=240; Offset+=4) {
                const double S=Run.DistanceM+Offset;
                const FVector A=Course.At(S)-Course.At(S-10), B=Course.At(S+10)-Course.At(S);
                if (A.Size2D()<500 || B.Size2D()<500) continue;
                const float K=(A.GetSafeNormal2D()-B.GetSafeNormal2D()).Size()*.1;
                const float Room=FMath::Max(0.f,Offset-.32f*Speed);
                Goal=FMath::Min(Goal,FMath::Sqrt(8.2f/FMath::Max(.001f,K)+2.f*7.5f*Room));
            }
        }
        if (Run.Started && !Run.Finished) {
            const FVector Local=Course.GetActorTransform().InverseTransformPosition(C->GetActorLocation());
            const double Offset=FVector::Dist2D(Local,Course.At(Run.DistanceM))*.01;
            if (Offset>HillMaxOffset) { HillMaxOffset=Offset; HillMaxOffsetAt=Run.DistanceM; }
        }
        if (Line && !PreviousDriver()) {
            // Desired acceleration is half the spatial derivative of the
            // squared-speed plan. Interpolate central differences between
            // nodes so the pedal doesn't jump at each 4 m station.
            const double Index=FMath::Clamp(PreviewIndex,1.,double(HillLimits.Num()-2));
            const int32 Node=FMath::Min(FMath::FloorToInt(Index),HillLimits.Num()-3);
            const float Accel=FMath::Lerp(HillLimits[Node+1]-HillLimits[Node-1],
                HillLimits[Node+2]-HillLimits[Node],Index-Node)/(4.*LineStep);
            const float Error=Goal-Speed;
            // Lead only opening, low-speed exits. Fade in the throttle
            // after releasing the brakes. Both still use normal input rates.
            const float Lead=AccelerationLead()*FMath::Clamp(Accel,0.f,6.f)*(1.f-FMath::SmoothStep(24.f,34.f,Speed));
            const float Pedal=(.38f+.25f*Error+Lead)*FMath::SmoothStep(-CoastMS,.15f,Error);
            C->SetControls(Pedal,.32f*(-Error-CoastMS),Steer);
        } else if (Line) C->SetControls(.38f+.25f*(Goal-Speed),.32f*(Speed-Goal-.1f),Steer);
        else C->SetControls(.34f+.18f*(Goal-Speed),.19f*(Speed-Goal-.35f),Steer);
        MaxSpeed=FMath::Max(MaxSpeed,Speed);
        if (Run.Finished || Run.OffRoad || (Run.Started && Speed<1.f)) {
            WorkflowReference->SetNumberField(TEXT("stage_s"),Run.Time);
            WorkflowReference->SetNumberField(TEXT("station_m"),Run.DistanceM);
            WorkflowReference->SetNumberField(TEXT("peak_kmh"),MaxSpeed*3.6);
            WorkflowReference->SetNumberField(TEXT("max_offset_m"),HillMaxOffset);
            WorkflowReference->SetNumberField(TEXT("max_offset_station_m"),HillMaxOffsetAt);
            WorkflowReference->SetNumberField(TEXT("broken_posts"),Course.BrokenPostCount());
            WorkflowReference->SetNumberField(TEXT("recoveries"),Run.Recoveries);
            WorkflowReference->SetNumberField(TEXT("splits"),Run.Splits.Num());
            Finish(Run.Finished && !Run.Recoveries && Run.Splits.Num()==4 && MaxSpeed>35.f &&
                (!Line || (HillMaxOffset<2.05 && !Course.BrokenPostCount() && !Run.Splits.Contains(0.))));
        }
        return;
    }
    C->SetControls(1,0,Flat ? 0.f : Steer);
    const double Distance=Flat ? (C->GetActorLocation().X-DriveStart.X+C->HillGridOffsetCm())*.01 : Run.DistanceM;
    if (Flat ? Distance<0 : !Run.Started) return;
    if (!WorkflowStage) {
        WorkflowStage=1;
        LastHillMilestone=Elapsed;
        WorkflowReference->SetNumberField(TEXT("line_kmh"),Speed*3.6);
    }
    const double RaceTime=Flat ? Elapsed-LastHillMilestone : Run.Time;
    if (RaceTime<3.30) return;
    const float Kmh=Speed*3.6f, Rpm=M->GetEngineRotationSpeed();
    const int32 Gear=M->GetCurrentGear();
    WorkflowReference->SetNumberField(TEXT("stage_s"),RaceTime);
    WorkflowReference->SetNumberField(TEXT("speed_kmh"),Kmh);
    WorkflowReference->SetNumberField(TEXT("gear"),Gear);
    WorkflowReference->SetNumberField(TEXT("rpm"),Rpm);
    WorkflowReference->SetNumberField(TEXT("station_m"),Distance);
    WorkflowReference->SetNumberField(TEXT("total_load_minus_weight_N"),C->ReadCorner(0).LoadN+C->ReadCorner(1).LoadN+
        C->ReadCorner(2).LoadN+C->ReadCorner(3).LoadN-C->VehicleMassKg*9.80665);
    const bool Valid=C->IsRaceHill() && (Flat || !Run.OffRoad) && !Run.Recoveries && RaceTime<3.33 &&
        FMath::Abs(Kmh-130.36f)<10.f && Gear==4 && FMath::Abs(Rpm-6985.f)<750.f;
    C->DrivePad();
    const bool Restored=M->EngineSetup.MaxRPM==6500 && M->EngineSetup.MaxTorque==C->EngineTorqueNm &&
        M->TransmissionSetup.FinalRatio==3.9f && M->TransmissionSetup.ForwardGearRatios[3]==1.1f;
    WorkflowReference->SetBoolField(TEXT("lab_restored"),Restored);
    Finish(Valid && Restored);
}
