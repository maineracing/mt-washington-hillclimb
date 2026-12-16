#include "CarLab.h"
#include "CarMovement.h"
#include "CarCone.h"
#include "CarDirtGround.h"
#include "CarPresets.h"
#include "UObject/UObjectIterator.h"
#include "ChaosVehicleWheel.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Dom/JsonObject.h"

void ACarLabGameMode::TickSeasonTest(ACarPawn* C)
{
    if(!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& R=*WorkflowReference;
    auto Finish=[&](bool Pass) {
        R.SetNumberField(TEXT("stage"),WorkflowStage);
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Pass);
    };
    auto Next=[&](){++WorkflowStage;Elapsed=0;};
    auto* M=CastChecked<UCarMovement>(C->Movement());
    if(WorkflowStage==0) {
        C->OpenGarage();
        for(int I=0;I<CarPresets::Count;++I) {
            C->ApplyPreset(I);
            if(!C->IsSetupJsonValid(C->SetupJson()) || C->FrontBiasPct!=CarPresets::List[I].FrontBias){Finish(false);return;}
        }
        R.SetNumberField(TEXT("presets"),CarPresets::Count);
        C->SetupRow=C->BiasRow;
        C->SetupLess();
        C->DriveDirtPad();
        C->JumpStart();
        Next();return;
    }
    if(!C->DirtSite || !C->bDirtPad || M->bWinter!=C->OnSnow()){Finish(false);return;}
    const FVector P=(C->GetActorLocation()-C->DirtSite->GetActorLocation())*.01;
    const float Speed=M->GetForwardSpeed()*.01f;
    auto PulseStart=[&](double Y) {
        C->ResetCar();
        C->SetActorLocation(C->DirtSite->GetActorLocation()+FVector(-13700,Y*100.,15),false,nullptr,ETeleportType::TeleportPhysics);
        Next();
    };
    if(WorkflowStage==1 || WorkflowStage==2) {
        const bool Winter=WorkflowStage==2;
        // Chaos builds the simulation from the class defaults, separately
        // from the cosmetic wheel instances. Sample actual pedal torque on
        // the run-up with slight throttle to exclude engine braking.
        const float Front=GetDefault<UCarFrontWheel>()->MaxBrakeTorque;
        const float Rear=GetDefault<UCarRearWheel>()->MaxBrakeTorque;
        R.SetNumberField(TEXT("front_fraction"),Front/(Front+Rear));
        if(!FMath::IsNearlyEqual(Front/(Front+Rear),.61f,.001f) || !FMath::IsNearlyEqual(Front+Rear,C->UsesRaceCar()?2300.f:2500.f,1.f)
            || M->Handling.Proportion!=0 || C->OnSnow()!=Winter){Finish(false);return;}
        if(!Winter && P.X>-31 && P.X<-14) {
            C->SetControls(.12f,.21f,0);
            const float F=M->GetWheelState(0).BrakeTorque, B=M->GetWheelState(2).BrakeTorque;
            if(F+B>50 && P.X>-20)R.SetNumberField(TEXT("measured_front_fraction"),F/(F+B));
            if(Elapsed<22.f)return;
        }
        // Drive up the ramp on engine power only. An airborne frame
        // requires all four contacts to be absent after leaving the ground.
        C->SetControls(Elapsed>.75f ? FMath::Clamp((26.f-Speed)*.3f,0.f,1.f) : 0.f,0,0);
        // Allow the suspension to settle after the first axle touches.
        if(P.X<165. && Elapsed<22.f)return;
        int Contacts=0;
        for(int I=0;I<4;++I)Contacts+=M->GetWheelState(I).bInContact;
        R.SetNumberField(Winter?TEXT("winter_air_s"):TEXT("summer_air_s"),C->LastFlight);
        R.SetNumberField(Winter?TEXT("winter_x"):TEXT("summer_x"),P.X);
        R.SetNumberField(Winter?TEXT("winter_landed_wheels"):TEXT("summer_landed_wheels"),Contacts);
        R.SetNumberField(Winter?TEXT("winter_up"):TEXT("summer_up"),C->GetActorUpVector().Z);
        if(C->LastFlight<.25f || P.X<165 || Contacts!=4 || C->GetActorUpVector().Z<.95){Finish(false);return;}
        if(!Winter) {
            C->DriveWinterPad();
            C->JumpStart();
            Next();return;
        }
        PulseStart(82);return;
    }
    C->SetControls(0,Elapsed>=1.05f?1.f:0.f,0);
    if(Elapsed<.7f)return;
    if(Elapsed<1.05f){C->GetMesh()->SetPhysicsLinearVelocity(FVector(1450,0,0));return;}
    if(Elapsed<1.50f)return;
    if(WorkflowStage==3) {
        R.SetNumberField(TEXT("snow_exit_m_s"),Speed);
        R.SetNumberField(TEXT("snow_cm"),M->GetWheelState(0).ContactPoint.Z-DirtGround::Origin.Z);
        PulseStart(105);return;
    }
    if(WorkflowStage==4) {
        R.SetNumberField(TEXT("ice_exit_m_s"),Speed);
        C->DriveDirtPad();
        PulseStart(82);return;
    }
    R.SetNumberField(TEXT("dry_exit_m_s"),Speed);
    R.SetNumberField(TEXT("summer_cm"),M->GetWheelState(0).ContactPoint.Z-DirtGround::Origin.Z);
    C->DriveRally();
    Finish(!M->bWinter && C->OnRally() && R.HasField(TEXT("measured_front_fraction")) &&
        FMath::Abs(R.GetNumberField(TEXT("measured_front_fraction"))-.61)<.002 &&
        R.GetNumberField(TEXT("ice_exit_m_s"))>R.GetNumberField(TEXT("snow_exit_m_s"))+.35 &&
        R.GetNumberField(TEXT("snow_exit_m_s"))>Speed+.25 && FMath::Abs(R.GetNumberField(TEXT("summer_cm")))<.3 &&
        FMath::Abs(R.GetNumberField(TEXT("snow_cm"))-DirtGround::SnowCm)<.3);
}

// Compare the heading of travel as well as the body angle. Extra tire slip
// alone could mean the chassis rotated while the car still ran wide.
void ACarLabGameMode::TickDirtPadTest(ACarPawn* C)
{
    if(!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& R=*WorkflowReference;
    auto Finish=[&](bool Pass) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Pass);
    };
    if(TestName==TEXT("pad_features")) {
        auto Next=[&](){++WorkflowStage;Elapsed=0;};
        auto Position=[&](double X,double Y,double Z) {
            C->ResetCar();
            C->SetActorLocation(DirtGround::Origin+FVector(X,Y,Z)*100.,false,nullptr,ETeleportType::TeleportPhysics);
        };
        auto Gate=[&]() -> UCarCone* {
            for(TObjectIterator<UCarCone> It;It;++It)
                if(It->GetWorld()==GetWorld() && It->Home.Equals(DirtGround::Origin+FVector(-15300,9900,1),.2))return *It;
            return nullptr;
        };
        if(WorkflowStage==0) {
            C->TireType=ECarTire::Dirt;
            C->DriveRally();
            C->DriveDirtPad();
            int Dirt=0,Rally=0,Circuit=0,Facility=0;
            for(TObjectIterator<UCarCone> It;It;++It) {
                if(It->GetWorld()!=GetWorld() || !It->IsSimulatingPhysics())continue;
                if(It->GetOwner()==C->DirtSite) ++Dirt;
                else if(It->GetOwner()->IsA<ACarLabTrack>()) ++Circuit;
                else if(It->Home.X<-150000) ++Rally;
                else ++Facility;
            }
            R.SetNumberField(TEXT("dirt_cones"),Dirt); R.SetNumberField(TEXT("rally_cones"),Rally);
            R.SetNumberField(TEXT("circuit_cones"),Circuit); R.SetNumberField(TEXT("facility_cones"),Facility);
            if(!C->bDirtPad || !Gate()){Finish(false);return;}
            Position(-173,98.2,.15);
            Next();return;
        }
        if(WorkflowStage==1) {
            C->SetControls(Elapsed>.7f?.8f:0.f,0,0);
            if(Elapsed<.65f)R.SetNumberField(TEXT("rest_error_cm"),FVector::Dist(Gate()->Home,Gate()->GetComponentLocation()));
            AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,float(FMath::RadiansToDegrees(FMath::Acos(Gate()->GetUpVector().Z))));
            if(C->GetActorLocation().X-DirtGround::Origin.X<-14200 && Elapsed<6.f)return;
            R.SetNumberField(TEXT("cone_moved_m"),FVector::Dist(Gate()->Home,Gate()->GetComponentLocation())*.01);
            R.SetNumberField(TEXT("peak_cone_tilt_deg"),AIPeakSlipDeg);
            Position(165,130,2.40);
            Next();return;
        }
        if(WorkflowStage==2) {
            C->SetControls(0,1,0);
            if(Elapsed<1.35f)return;
            R.SetNumberField(TEXT("cone_reset_cm"),FVector::Dist(Gate()->Home,Gate()->GetComponentLocation()));
            R.SetNumberField(TEXT("bank_roll_deg"),FMath::Abs(C->GetActorRotation().Roll));
            Position(-137,82,.15);
            Next();return;
        }
        // Repeat the same braking pulse through the centre of a pool.
        C->SetControls(0,Elapsed>=1.05f?1.f:0.f,0);
        if(Elapsed<.7f)return;
        if(Elapsed<1.05f){ C->GetMesh()->SetPhysicsLinearVelocity(FVector(1450,0,0));return; }
        if(Elapsed<1.50f)return;
        const float Speed=C->Movement()->GetForwardSpeed()*.01f;
        if(WorkflowStage==3) {
            R.SetNumberField(TEXT("dry_exit_m_s"),Speed);
            Position(-137,105,.15);
            Next();return;
        }
        R.SetNumberField(TEXT("wet_exit_m_s"),Speed);
        Finish(R.GetNumberField(TEXT("rest_error_cm"))<5 && R.GetNumberField(TEXT("cone_moved_m"))>1 &&
            R.GetNumberField(TEXT("cone_reset_cm"))<5 && R.GetNumberField(TEXT("bank_roll_deg"))>10 &&
            R.GetNumberField(TEXT("bank_roll_deg"))<20 && Speed>R.GetNumberField(TEXT("dry_exit_m_s"))+.35 &&
            R.GetNumberField(TEXT("facility_cones"))>=7 && R.GetNumberField(TEXT("circuit_cones"))>0 &&
            R.GetNumberField(TEXT("rally_cones"))>0);
        return;
    }
    const int Run=WorkflowStage/3,Phase=WorkflowStage%3;
    const bool Soil=Run<3;
    const FString Key=FString(Soil?TEXT("soil_"):TEXT("gravel_"))+CarTires::BalanceName(EDirtBalance(Run%3));
    auto* M=C->Movement();
    if(!Phase) {
        C->TireType=ECarTire::Dirt;
        C->DirtBalance=EDirtBalance(Run%3);
        C->DriveDirtPad();
        if(!C->bDirtPad || C->bOnCircuit || !CastChecked<UCarMovement>(M)->bRally){Finish(false);return;}
        // Start clear of the movable gate and water for the dry comparison.
        C->AddActorWorldOffset(FVector(0,Soil?-1600:-20600,0),false,nullptr,ETeleportType::TeleportPhysics);
        Elapsed=AIPeakSlipDeg=0;
        ++WorkflowStage;
        return;
    }
    const float Speed=M->GetForwardSpeed()*.01f;
    if(Elapsed>14 || !C->bDirtPad){Finish(false);return;}
    if(Phase==1) {
        C->SetControls(Elapsed>.65f?.82f:0.f,0,0);
        if(Speed<15.f)return;
        Elapsed=0;
        DriveStart=C->GetActorLocation();
        ++WorkflowStage;
    }
    for(int I=0;I<4;++I) {
        const auto& W=M->GetWheelState(I);
        if(!W.bInContact || !W.PhysMaterial.IsValid() || W.PhysMaterial->GetFName()!=(Soil?FName(TEXT("PM_OffRoad")):FName(TEXT("PM_LooseGravel")))) {
            R.SetStringField(TEXT("unexpected_contact"),Key);
            Finish(false);return;
        }
    }
    const bool Turning=Elapsed<1.8f;
    C->SetControls(Turning?.55f:.22f,0,Turning?.62f:0.f);
    AIPeakSlipDeg=FMath::Max3(AIPeakSlipDeg,C->ReadCorner(2).SlipDeg,C->ReadCorner(3).SlipDeg);
    if(Turning) {
        R.SetNumberField(Key+TEXT("_travel_deg"),C->GetVelocity().Rotation().Yaw);
        R.SetNumberField(Key+TEXT("_inward_m"),(C->GetActorLocation().Y-DriveStart.Y)*.01);
        R.SetNumberField(Key+TEXT("_speed"),Speed);
        return;
    }
    if(Elapsed<3.2f)return;
    const float Rate=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    R.SetNumberField(Key+TEXT("_slip"),AIPeakSlipDeg);
    R.SetNumberField(Key+TEXT("_rate"),Rate);
    if(Rate>12 || Speed<6 || AIPeakSlipDeg>24 || R.GetNumberField(Key+TEXT("_travel_deg"))<5)
        R.SetBoolField(TEXT("unstable"),true);
    if(Run<5){++WorkflowStage;return;}
    for(const FString Surface:{FString(TEXT("soil_")),FString(TEXT("gravel_"))}) {
        if(R.GetNumberField(Surface+TEXT("Sport_travel_deg"))<=R.GetNumberField(Surface+TEXT("Stable_travel_deg"))+1 ||
           R.GetNumberField(Surface+TEXT("Loose_travel_deg"))<=R.GetNumberField(Surface+TEXT("Sport_travel_deg")) ||
           R.GetNumberField(Surface+TEXT("Sport_inward_m"))<=R.GetNumberField(Surface+TEXT("Stable_inward_m")) ||
           R.GetNumberField(Surface+TEXT("Loose_inward_m"))<=R.GetNumberField(Surface+TEXT("Sport_inward_m")))
            R.SetBoolField(TEXT("wide"),true);
    }
    C->ResetCar();
    const bool Restart=C->bDirtPad && C->GetActorLocation().Y>0;
    C->MenuAction(TEXT("MenuPad"));
    R.SetBoolField(TEXT("reset_and_exit"),Restart && !C->bDirtPad && !CastChecked<UCarMovement>(M)->bRally && !C->UsesRaceCar());
    Finish(R.GetBoolField(TEXT("reset_and_exit")) && !R.HasField(TEXT("unstable")) && !R.HasField(TEXT("wide")));
}

// Repeat a turn at the same entry speed. The longer balance test also covers
// throttle, sustained lever input and the softer middle section on each tire.
void ACarLabGameMode::TickRallyBrakeTest(ACarPawn* C)
{
    if (!WorkflowReference) WorkflowReference=MakeShared<FJsonObject>();
    auto& Report=*WorkflowReference;
    auto Finish=[&](bool Passed) {
        bWroteReport=true;
        WriteLabTest(TestName,WorkflowReference.ToSharedRef(),Passed);
    };
    auto* M=C->Movement();
    const bool SnowHold=TestName==TEXT("snow_handbrake");
    if(SnowHold || TestName==TEXT("brake_turn")) {
        // Same flat lane, entry speed and steering in both directions. Keep
        // coasting as the control so slowing down alone cannot pass the test.
        const int Run=WorkflowStage/3, Phase=WorkflowStage%3;
        const bool Winter=SnowHold || Run>=6;
        const float Entry=SnowHold ? 18.f : 14.f;
        const float Release=SnowHold ? 1.15f : .65f;
        const float Side=Run%6<3 ? 1.f : -1.f;
        const FString Turn=FString(Winter?TEXT("snow_"):TEXT("soil_"))+(Side>0?TEXT("right_"):TEXT("left_"));
        const bool Lever=Run%3==1, Pedal=Run%3==2;
        const TCHAR* Input=Lever?TEXT("lever"):Pedal?TEXT("pedal"):TEXT("coast");
        const FString Key=Turn+Input;
        if(!Phase) {
            if(SnowHold && !Run) {
                // Snow & Ice chassis with Sport balance and both assists off.
                C->ApplyPreset(3);
                CastChecked<UCarMovement>(M)->SetRallyBrakeLevel(2);
                Report.SetStringField(TEXT("handbrake"),TEXT("Firm"));
            }
            C->TireType=ECarTire::Dirt;
            C->DirtBalance=EDirtBalance::Sport;
            C->DriverAids={ECarAssist::Off,ECarAssist::Off};
            C->FrontBiasPct=SnowHold ? 58 : 0;
            C->StartDirtPad(Winter);
            if(!C->bDirtPad || C->OnSnow()!=Winter){Finish(false);return;}
            C->AddActorWorldOffset(FVector(0,-1600,0),false,nullptr,ETeleportType::TeleportPhysics);
            if(!Run)Report.SetObjectField(TEXT("setup"),C->SetupJson());
            Report.SetObjectField(Key,MakeShared<FJsonObject>());
            Elapsed=AIPeakSlipDeg=0;
            ++WorkflowStage;
            return;
        }
        auto& Result=*Report.GetObjectField(Key);
        const float Speed=M->GetForwardSpeed()*.01f;
        if(Phase==1) {
            C->SetControls(0,0,0);
            if(Elapsed<.75f)return;
            if(Elapsed<1.15f){C->GetMesh()->SetPhysicsLinearVelocity(FVector(Entry*100.f,0,0));return;}
            Result.SetNumberField(TEXT("entry_m_s"),Speed);
            if(FMath::Abs(Speed-Entry)>.4f){Finish(false);return;}
            StartYaw=C->GetActorRotation().Yaw;
            Elapsed=0;
            ++WorkflowStage;
        }
        if(Lever && Elapsed>=.35f && Elapsed<Release)C->HandbrakeOn();else C->HandbrakeOff();
        if(Lever && Elapsed>=.35f && !Result.HasField(TEXT("marker"))) {
            C->MarkTelemetry();
            Result.SetNumberField(TEXT("marker"),C->LogMarker);
        }
        const float SteerUntil=SnowHold ? Release : .85f;
        const float Steering=Side*(SnowHold ? .30f : .46f);
        C->SetControls(0,Pedal && Elapsed>=.35f && Elapsed<.80f ? 1.f : 0.f,Elapsed<SteerUntil ? Steering : 0.f);
        for(int I=0;I<4;++I) {
            const auto& W=M->GetWheelState(I);
            if(!W.bInContact || !W.PhysMaterial.IsValid() || W.PhysMaterial->GetFName()!=TEXT("PM_OffRoad") ||
               DirtGround::Wetness(W.ContactPoint)>0.f){Report.SetStringField(TEXT("unexpected_contact"),Key);Finish(false);return;}
        }
        const float Yaw=Side*FMath::FindDeltaAngleDegrees(StartYaw,float(C->GetActorRotation().Yaw));
        const float Rate=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
        AIPeakSlipDeg=FMath::Max3(AIPeakSlipDeg,C->ReadCorner(2).SlipDeg,C->ReadCorner(3).SlipDeg);
        if(Elapsed>=(SnowHold ? .50f : .55f) && Elapsed<Release) {
            auto Spin=[&](int I){return FMath::Abs(M->Wheels[I]->GetWheelAngularVelocity());};
            const float Front=FMath::Min(Spin(0),Spin(1)), Rear=FMath::Max(Spin(2),Spin(3));
            double MinFront=Front,MaxRear=Rear;
            Result.TryGetNumberField(TEXT("front_min_rad_s"),MinFront);
            Result.TryGetNumberField(TEXT("rear_max_rad_s"),MaxRear);
            Result.SetNumberField(TEXT("front_min_rad_s"),FMath::Min(MinFront,double(Front)));
            Result.SetNumberField(TEXT("rear_max_rad_s"),FMath::Max(MaxRear,double(Rear)));
            if(Lever && (Front<10.f || Rear>(SnowHold ? .001f : .5f)))Report.SetStringField(TEXT("wrong_lock"),Key);
            if(SnowHold && Lever) {
                for(int I=2;I<4;++I) {
                    // Check the angle used by wheel animation as well as the hub speed.
                    const TCHAR* Field=I==2 ? TEXT("locked_rl_deg") : TEXT("locked_rr_deg");
                    const double Angle=M->Wheels[I]->GetRotationAngle();
                    if(!Result.HasField(Field))Result.SetNumberField(Field,Angle);
                    if(FMath::Abs(FMath::FindDeltaAngleDegrees(Result.GetNumberField(Field),Angle))>.01 ||
                       FMath::Abs(M->GetWheelState(I).DriveTorque)>1.f)
                        Report.SetStringField(TEXT("wrong_lock"),Key);
                }
            }
        }
        if(Elapsed<1.15f) {
            Result.SetNumberField(TEXT("yaw_deg"),Yaw);
            Result.SetNumberField(TEXT("travel_deg"),Side*C->GetVelocity().Rotation().Yaw);
            if(SnowHold) {
                Result.SetNumberField(TEXT("hold_yaw_rate_deg_s"),Side*C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
                Result.SetNumberField(TEXT("hold_speed_m_s"),C->GetVelocity().Size2D()*.01);
            }
        }
        if(Elapsed<2.25f)return;
        if(!Result.HasField(TEXT("exit_m_s"))) {
            Result.SetNumberField(TEXT("rear_slip_deg"),AIPeakSlipDeg);
            Result.SetNumberField(TEXT("exit_m_s"),Speed);
            Result.SetNumberField(TEXT("residual_deg_s"),Rate);
            Result.SetNumberField(TEXT("exit_yaw_deg"),Yaw);
        }
        if(Elapsed<3.f)return;
        Result.SetNumberField(TEXT("settled_deg_s"),Rate);
        const double Heading=Result.GetNumberField(TEXT("yaw_deg"));
        const double Slip=Result.GetNumberField(TEXT("rear_slip_deg"));
        const auto& Coast=*Report.GetObjectField(Turn+TEXT("coast"));
        // Both braking inputs must rotate the car into the turn and break
        // rear grip. Guard against spins, rolling to a stop and one-sided yaw.
        if((Lever || Pedal) && (Heading<Coast.GetNumberField(TEXT("yaw_deg"))+2.5 ||
            Slip<Coast.GetNumberField(TEXT("rear_slip_deg"))+4.))
            Report.SetStringField(TEXT("weak_rotation"),Key);
        if(SnowHold && Lever) {
            // A stopped axle should let the tail slide out, then roll again as we unwind.
            if(Heading-Result.GetNumberField(TEXT("travel_deg"))<15. ||
               Result.GetNumberField(TEXT("hold_yaw_rate_deg_s"))<Coast.GetNumberField(TEXT("hold_yaw_rate_deg_s"))+8. ||
               Result.GetNumberField(TEXT("hold_speed_m_s"))>=Coast.GetNumberField(TEXT("hold_speed_m_s")))
                Report.SetStringField(TEXT("weak_rotation"),Key);
            for(int I=2;I<4;++I)
                if(FMath::Abs(M->GetWheelState(I).SlipMagnitude)>100.f)Report.SetStringField(TEXT("slow_release"),Key);
        }
        if(Heading<5 || Result.GetNumberField(TEXT("travel_deg"))<5 || Slip>(SnowHold ? 40 : 20) ||
           Yaw>75 || Speed<5 || Rate>8 || !Result.HasField(TEXT("rear_max_rad_s")))
            Report.SetStringField(TEXT("unstable"),Key);
        if(Side<0) {
            const auto& Right=*Report.GetObjectField(FString(Winter?TEXT("snow_right_"):TEXT("soil_right_"))+Input);
            if(FMath::Abs(Heading-Right.GetNumberField(TEXT("yaw_deg")))>1. ||
               FMath::Abs(Slip-Right.GetNumberField(TEXT("rear_slip_deg")))>1.)
                Report.SetStringField(TEXT("asymmetric"),Key);
        }
        if(Run<(SnowHold ? 5 : 11)){++WorkflowStage;return;}
        Finish(!Report.HasField(TEXT("weak_rotation")) && !Report.HasField(TEXT("unstable")) &&
               !Report.HasField(TEXT("wrong_lock")) && !Report.HasField(TEXT("slow_release")) && !Report.HasField(TEXT("asymmetric")));
        return;
    }
    if(TestName==TEXT("rear_lock")) {
        const int Run=WorkflowStage/3,Phase=WorkflowStage%3;
        const TCHAR* Names[]={TEXT("soil"),TEXT("gravel"),TEXT("circuit"),TEXT("pad"),TEXT("snow"),TEXT("snow_coast")};
        const FString Key=Names[Run];
        if(!Phase) {
            C->TireType=Run<2 || Run>=4 ? ECarTire::Dirt:ECarTire::Racing;
            if(Run==0)C->DriveDirtPad();
            if(Run==1)C->DriveRally();
            if(Run==2)C->DriveTrack();
            if(Run==3)C->DrivePad();
            if(Run>=4)C->DriveWinterPad();
            if(C->bDirtPad)C->AddActorWorldOffset(FVector(0,-1600,0),false,nullptr,ETeleportType::TeleportPhysics);
            Elapsed=0;
            ++WorkflowStage;
            return;
        }
        if(Elapsed>10.f){Finish(false);return;}
        if(Phase==1) {
            C->SetControls(Elapsed>.6f?.8f:0.f,0,0);
            if(M->GetForwardSpeed()<1400.f)return;
            Elapsed=0;
            ++WorkflowStage;
        }
        // Hold a little throttle to exclude engine braking from the readings.
        C->SetControls(Run==5 && Elapsed>=.72f ? 0.f : .16f,0,0);
        if(Elapsed<.72f)C->HandbrakeOn();else C->HandbrakeOff();
        if(Elapsed>.23f && Elapsed<.69f) {
            for(int I=0;I<4;++I) {
                const auto& State=M->GetWheelState(I);
                const float Spin=FMath::Abs(M->Wheels[I]->GetWheelAngularVelocity());
                const FString Metric=Key+FString::Printf(TEXT("_wheel_%d_rad_s"),I);
                double Extreme=I<2?1.e6:0.;
                Report.TryGetNumberField(Metric,Extreme);
                Report.SetNumberField(Metric,I<2?FMath::Min(Extreme,double(Spin)):FMath::Max(Extreme,double(Spin)));
                if(!State.bInContact || (I<2 ? Spin<10 || State.BrakeTorque>1.f :
                    Spin>.5f || State.BrakeTorque<500.f || FMath::Abs(State.DriveTorque)>1.f))
                    Report.SetBoolField(Key+TEXT("_wrong_axle_or_unlocked"),true);
            }
        }
        // At the fixed test frame rate, both rear tires should pass through
        // partial slip on release, then catch up to road speed without a kick.
        if(Elapsed>=.72f) {
            const float Road=FMath::Max(M->GetForwardSpeed(),100.f);
            for(int I=2;I<4;++I) {
                const float Ratio=FMath::Abs(M->Wheels[I]->GetWheelAngularVelocity())*M->Wheels[I]->WheelRadius/Road;
                const FString Prefix=Key+FString::Printf(TEXT("_wheel_%d"),I);
                if(Ratio>.05f && Ratio<.95f)Report.SetBoolField(Prefix+TEXT("_rolling_up"),true);
                if(Ratio>.95f && !Report.HasField(Prefix+TEXT("_recovery_s")))
                    Report.SetNumberField(Prefix+TEXT("_recovery_s"),Elapsed-.72f);
            }
        }
        if(Elapsed<1.6f)return;
        bool Recovered=Report.HasField(Key+TEXT("_wheel_3_rad_s")) && !Report.HasField(Key+TEXT("_wrong_axle_or_unlocked"));
        for(int I=2;I<4;++I) {
            const FString Prefix=Key+FString::Printf(TEXT("_wheel_%d"),I);
            Recovered &= Report.HasField(Prefix+TEXT("_rolling_up")) && Report.HasField(Prefix+TEXT("_recovery_s")) &&
                FMath::Abs(M->Wheels[I]->GetWheelAngularVelocity())>5.f;
        }
        Report.SetBoolField(Key+TEXT("_locked_and_released"),Recovered);
        if(!Recovered)Report.SetBoolField(TEXT("failed"),true);
        if(Run+1<UE_ARRAY_COUNT(Names)){++WorkflowStage;return;}
        Finish(!Report.HasField(TEXT("failed")));return;
    }
    const bool Balance=TestName==TEXT("rally_balance");
    const int32 Run=WorkflowStage/3;
    constexpr int32 RunsPerSurface=3*int32(ECarTire::Count);
    const bool Soil=Run>=RunsPerSurface;
    const bool Pull=Balance ? Run%3==2 : Run>0;
    const int32 Phase=WorkflowStage%3;
    if (!Phase) {
        const int32 Level=!Balance && Run>1 ? (Run==2 ? 0 : 2) : 1;
        CastChecked<UCarMovement>(M)->SetRallyBrakeLevel(Level);
        C->TireType=Balance ? ECarTire((Run%RunsPerSurface)/3) : ECarTire::Dirt;
        C->DriveRally();
        if (Soil && C->OnRally()) {
            const auto* Path=C->CircuitRoute();
            C->SetActorLocation(Path->GetLocationAtDistanceAlongSpline(48200.f,ESplineCoordinateSpace::World),
                false,nullptr,ETeleportType::TeleportPhysics);
            C->RecoverRally();
        }
        Elapsed=AIPeakSlipDeg=0;
        ++WorkflowStage;
        return;
    }
    const float Speed=M->GetForwardSpeed()*.01f;
    if (!C->OnRally() || Elapsed>12.f) { Finish(false); return; }
    if (Phase==1) {
        if (Soil) {
            // The straight before the soil right-hander is too short for a
            // standing start on every tire. Roll in with the wheels spun up.
            C->SetControls(0,0,0);
            if (Elapsed<.75f) return;
            if (Elapsed<1.15f) {
                C->GetMesh()->SetPhysicsLinearVelocity(1400.*C->GetActorForwardVector());
                return;
            }
            if (FMath::Abs(Speed-14.f)>.5f) { Finish(false); return; }
        } else {
            C->SetControls(Elapsed>.75f ? .75f : 0.f,0,0);
            if (Speed<14.f) return;
        }
        if (Balance) {
            const FName Expected=Soil ? TEXT("PM_OffRoad") : TEXT("PM_LooseGravel");
            for (int I=0;I<4;++I) {
                const auto& W=M->GetWheelState(I);
                if (!W.bInContact || !W.PhysMaterial.IsValid() || W.PhysMaterial->GetFName()!=Expected) {
                    Report.SetNumberField(TEXT("unexpected_surface_run"),Run);
                    Finish(false);
                    return;
                }
            }
        }
        StartYaw=C->GetActorRotation().Yaw;
        Elapsed=0;
        ++WorkflowStage;
    }
    const bool Held=Pull && Elapsed>=.32f && Elapsed<(Balance ? .97f : .62f);
    if (Held) C->HandbrakeOn(); else C->HandbrakeOff();
    if (Balance) {
        const float Gas=Run%3==1 && Elapsed>.2f && Elapsed<.85f ? .70f : Elapsed>1.f ? .22f : 0.f;
        C->SetControls(Gas,0,Elapsed<.85f ? .66f : 0.f);
    } else C->SetControls(Elapsed>.78f ? .28f : 0.f,0,Elapsed<.72f ? .57f : 0.f);
    if (Held) {
        const auto& Rear=M->GetWheelState(2);
        const float Ratio=-Rear.SlipMagnitude/FMath::Max(100.f,M->GetForwardSpeed());
        double Peak=0;
        Report.TryGetNumberField(TEXT("peak_rear_lock_fraction"),Peak);
        Report.SetNumberField(TEXT("peak_rear_lock_fraction"),FMath::Max(Peak,double(Ratio)));
    }
    const float RearSlip=FMath::Max(C->ReadCorner(2).SlipDeg,C->ReadCorner(3).SlipDeg);
    AIPeakSlipDeg=FMath::Max(AIPeakSlipDeg,RearSlip);
    if (Elapsed<(Balance ? 2.1f : 1.35f)) return;
    const float Yaw=FMath::FindDeltaAngleDegrees(StartYaw,float(C->GetActorRotation().Yaw));
    const float Rate=FMath::Abs(C->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z);
    if (Balance) {
        const FString Key=FString(Soil ? TEXT("soil_") : TEXT(""))+CarTires::Name(C->TireType)+
            (Pull ? TEXT("_hold") : Run%3==1 ? TEXT("_power") : TEXT("_lift"));
        Report.SetNumberField(Key+TEXT("_yaw"),Yaw);
        Report.SetNumberField(Key+TEXT("_slip"),AIPeakSlipDeg);
        Report.SetNumberField(Key+TEXT("_rate"),Rate);
        Report.SetNumberField(Key+TEXT("_speed"),Speed);
        const bool Recovered=Yaw>4 && Yaw<85 && Rate<15 && Speed>7 && AIPeakSlipDeg<20;
        if (!Recovered) {
            Report.SetBoolField(Key+TEXT("_unstable"),true);
            Report.SetBoolField(TEXT("unstable"),true);
        }
        if (Run+1<2*RunsPerSurface) { ++WorkflowStage; return; }
        const bool Rotates=Report.GetNumberField(TEXT("Dirt_power_slip"))>4 &&
            Report.GetNumberField(TEXT("Dirt_hold_yaw"))>Report.GetNumberField(TEXT("Dirt_lift_yaw"))+2;
        Finish(!Report.HasField(TEXT("unstable")) && Report.GetNumberField(TEXT("peak_rear_lock_fraction"))>.85 &&
            (!C->UsesRaceCar() || Rotates));
        return;
    }
    const TCHAR* Prefix[]={TEXT("coast"),TEXT("lever"),TEXT("gentle"),TEXT("firm")};
    Report.SetNumberField(FString(Prefix[Run])+TEXT("_yaw_deg"),Yaw);
    Report.SetNumberField(FString(Prefix[Run])+TEXT("_residual_deg_s"),Rate);
    Report.SetNumberField(FString(Prefix[Run])+TEXT("_peak_slip_deg"),AIPeakSlipDeg);
    if (!Pull) { ++WorkflowStage; return; }
    if (Run==1) {
        Report.SetNumberField(TEXT("exit_yaw_rate_deg_s"),Rate);
        Report.SetNumberField(TEXT("exit_speed_m_s"),Speed);
    }
    if (Rate>=12 || Speed<=6 || Yaw>=70) Report.SetBoolField(TEXT("unstable"),true);
    if (Run<3) { ++WorkflowStage; return; }
    const double Normal=Report.GetNumberField(TEXT("lever_yaw_deg"));
    Finish(!M->GetHandbrakeInput() && Report.GetNumberField(TEXT("peak_rear_lock_fraction"))>.85 &&
        Normal>Report.GetNumberField(TEXT("coast_yaw_deg"))+2. &&
        Normal>Report.GetNumberField(TEXT("gentle_yaw_deg")) && Yaw>Normal &&
        Report.GetNumberField(TEXT("lever_peak_slip_deg"))>Report.GetNumberField(TEXT("coast_peak_slip_deg"))+1. &&
        !Report.HasField(TEXT("unstable")));
}
