#include "CarLab.h"
#include "CornerRoad.h"
#include "CarVenues.h"
#include "CarMovement.h"
#include "CanvasItem.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Styling/CoreStyle.h"

namespace
{
FString StageTime(double Seconds)
{
    const int32 Cs=FMath::RoundToInt(Seconds*100.);
    return FString::Printf(TEXT("%02d:%02d.%02d"),Cs/6000,(Cs/100)%60,Cs%100);
}
}

void ACarLabHUD::DrawHillStage(const ACarPawn& Car,float Scale,float Width,float Height)
{
    const auto& Registry=FCarVenueRegistry::Get();
    const int32 Index=Registry.IndexOf(Car.HillRouteKey);
    const bool BaseHill=Car.HillRouteKey==Registry.Base(ECarRouteSource::Hill).Key;
    const auto& Run=Car.Hill;
    const auto& Course=*Car.HillCourse;
    if(!(Course.DistanceM>0.) || Course.Road.Num()<2)return;
    const auto& Best=Car.HillReference.Times;
    const auto* Movement=Car.Movement();
    const FLinearColor Ink(.96,.98,1), Muted(.57,.68,.74), Mint(.11,.94,.69), Amber(1,.55,.12);
    const FLinearColor Panel(.008,.017,.027,.88), Track(.12,.19,.23);
    auto Box=[&](float X,float Y,float W,float H,FLinearColor Color) {
        DrawRect(Color,X*Scale,(Y+MenuBarHeight)*Scale,W*Scale,H*Scale);
    };
    auto Line=[&](FVector2D A,FVector2D B,float W,FLinearColor Color) {
        DrawLine(A.X*Scale,(A.Y+MenuBarHeight)*Scale,B.X*Scale,(B.Y+MenuBarHeight)*Scale,Color,W*Scale);
    };
    auto Label=[&](const FString& S,float X,float Y,int32 Size,FLinearColor Color) {
        const auto Font=FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),FMath::Max(7,FMath::RoundToInt(Size*Scale)));
        FCanvasTextItem Item(FVector2D(X,Y+MenuBarHeight)*Scale,FText::FromString(S),GEngine->GetMediumFont(),Color);
        // Canvas checks the UFont cache even when using explicit Slate metrics.
        Item.SlateFontInfo=Font;
        Canvas->DrawItem(Item);
    };
    if(Course.IsRallyStage() && CornerRoad::Site(false) && !Run.Finished){
        Box(22,254,242,55,Panel);
        Label(CornerRoad::Readout(false,Car.GetActorLocation()),35,261,11,Amber);
        Label(FString::Printf(TEXT("%s  /  %s  /  TC %s  /  ABS %s"),CarTires::Name(Car.TireType),CarTires::BalanceName(Car.DirtBalance),FCarDriverAids::Label(Car.DriverAids.Traction),FCarDriverAids::Label(Car.DriverAids.ABS)),35,283,10,Muted);
    }
    const double Station=Run.DistanceM;
    const FVector Here=Course.At(Station);
    const FVector Tangent=Course.At(Station+12.)-Course.At(Station-12.);
    const double Grade=100.*Tangent.Z/FMath::Max(1.,Tangent.Size2D());
    const int32 Count=Course.SplitStations.Num();
    const bool Practice=Run.Practicing() && Course.SplitStations.IsValidIndex(Run.PracticeGate)
        && Course.SplitNames.IsValidIndex(Run.PracticeGate);
    const int32 Sector=Practice ? Run.PracticeGate+1 : Run.Splits.Num();
    const bool NextSplit=Course.SplitNames.IsValidIndex(Sector) && Sector<Count;
    const double Next=NextSplit?Course.SplitStations[Sector]:Course.DistanceM;
    const FString Name=NextSplit?Course.SplitNames[Sector]:(BaseHill?TEXT("Summit finish"):TEXT("Stage finish"));
    const float X=Width-328;
    const double Start=Practice ? Course.SplitStations[Run.PracticeGate] : 0.;
    const bool MissedStart=!Run.Started && Station>Start+5.;

    // Uphill-oriented strip map. Clip by distance from the car so even a
    // reversing switchback stays in frame. The arrow follows actual heading.
    if (!Car.bWheelTelemetryOpen && !Run.Finished) {
        Box(22,22,242,226,Panel);
        Box(22,22,4,38,Mint);
        if (Index!=INDEX_NONE) Label(Registry.Routes()[Index].Name.ToUpper(),39,32,12,Ink);
        const FVector F=Tangent.GetSafeNormal2D();
        const FVector R=FVector::CrossProduct(FVector::UpVector,F);
        const FVector2D Center(143,148);
        auto Map=[&](FVector P) {
            return FVector2D(FVector::DotProduct(P,R),-FVector::DotProduct(P,F));
        };
        const double PixelsPerCm=.0057;
        const FVector2D Origin(143,176);
        auto Inside=[&](FVector2D P) {
            return FMath::Abs(P.X-Center.X)<104 && P.Y>61 && P.Y<203;
        };
        FVector2D Prev;
        bool Visible=false;
        for (int32 M=-48; M<=264; M+=4) {
            const FVector2D Point=Origin+Map(Course.At(Station+M)-Here)*PixelsPerCm;
            const bool InBounds=Inside(Point);
            if (Visible && InBounds && !Point.Equals(Prev,.05))
                Line(Prev,Point,5.f,M<=0 ? Track : Ink);
            Visible=InBounds;
            Prev=Point;
        }
        if (Next-Station<264 && Next>=Station) {
            const FVector2D Point=Origin+Map(Course.At(Next)-Here)*PixelsPerCm;
            if (Inside(Point)) Box(Point.X-5,Point.Y-5,10,10,Amber);
        }
        const FVector Local=Course.GetActorTransform().InverseTransformPosition(Car.GetActorLocation());
        const FVector2D CarPos=Origin+Map(Local-Here).GetClampedToMaxSize(1800)*PixelsPerCm;
        const FVector2D Dir=Map(Car.GetActorForwardVector()).GetSafeNormal();
        const FVector2D Side(-Dir.Y,Dir.X);
        for (double Sign : {-1.,1.}) {
            const auto Tip=CarPos+Dir*9., Tail=CarPos-Dir*7.+Side*Sign*7.;
            Line(Tip,Tail,8,Panel);
            Line(Tip,Tail,4,Run.RejoinM.IsSet()?Amber:Mint);
        }
        Label(FString::Printf(TEXT("%.0f m     /     %+.1f%% grade"),Here.Z*.01,Grade),39,215,11,Mint);
    }

    // Clock and profile share the same horizontal station scale as the gates.
    Box(X,22,306,Run.Finished && !Practice ? 294 : 181,Panel);
    Box(X,22,306,3,Mint);
    Label(Practice ? FString::Printf(TEXT("PRACTICE  /  SECTOR %02d"),Sector+1) :
        Run.Finished ? (Run.NewBest ? TEXT("NEW PERSONAL BEST") : (BaseHill?TEXT("SUMMIT FINISH"):TEXT("STAGE FINISH"))) :
        Run.Started ? FString::Printf(TEXT("SECTOR  %02d / %02d"),Sector+1,Count+1) :
        FString(BaseHill ? TEXT("TOLL HOUSE   /   READY") : TEXT("START   /   READY")),X+16,36,11,Mint);
    Label(StageTime(Run.Time),X+15,54,27,Ink);
    if (Run.Recoveries) Label(FString::Printf(TEXT("+%d s"),Run.Recoveries*5),X+222,68,13,Amber);
    if (Run.Finished && Practice) {
        Label(Name+TEXT("   /   Complete"),X+16,112,11,Mint);
        Label(TEXT("L3 / F4   Retry sector"),X+16,145,11,Ink);
        Label(TEXT("X / R   Full stage"),X+16,168,11,Muted);
    } else if (Run.Finished) {
        Label(TEXT("SPLITS"),X+16,108,10,Muted);
        Label(TEXT("TIME"),X+153,108,10,Muted);
        Label(TEXT("VS BEST"),X+225,108,10,Muted);
        for (int32 I=0; I<=Count; ++I) {
            const double T=I==Count ? Run.Time : Run.Splits.IsValidIndex(I) ? Run.Splits[I] : 0.;
            const float Y=133+I*26;
            Label(Course.SplitNames.IsValidIndex(I)?Course.SplitNames[I]:FString(BaseHill?TEXT("Summit"):TEXT("Finish")),X+16,Y,10,Ink);
            Label(T>0.?StageTime(T):FString(TEXT("Missed")),X+138,Y,10,T>0.?Ink:Amber);
            if (T>0. && Best.IsValidIndex(I)) {
                const double D=T-Best[I];
                Label(FString::Printf(TEXT("%+.2f"),D),X+225,Y,10,D<=0?Mint:Amber);
            }
        }
        Label(Run.SaveFailed ? TEXT("Best saved for this session only") :
            Run.Splits.Contains(0.) ? TEXT("Missed split   /   unranked") : TEXT("X / R   Restart       Menu / Tab   Garage"),
            X+16,281,10,Muted);
    } else {
        const double Base=Course.IsRallyStage()?Course.MinElevationCm:Course.Road[0].Z;
        const double Top=Course.IsRallyStage()?Course.MaxElevationCm:Course.Road.Last().Z;
        auto Profile=[&](double M) {
            return FVector2D(X+16+274*M/Course.DistanceM,148.-40.*(Course.At(M).Z-Base)/FMath::Max(1.,Top-Base));
        };
        FVector2D A=Profile(0.);
        for (int32 I=1; I<=60; ++I) {
            const double M=I*Course.DistanceM/60.;
            const auto B=Profile(M);
            Line(A,B,3,M<=Station?Mint:Muted);
            A=B;
        }
        for (double M : Course.SplitStations) {
            const auto B=Profile(M);
            Box(B.X-2,B.Y-5,4,10,M<=Station?Mint:Ink);
        }
        const auto Dot=Profile(Station);
        Box(Dot.X-4,Dot.Y-4,8,8,Mint);
        Label(FString::Printf(TEXT("%.2f / %.2f km"),Station*.001,Course.DistanceM*.001),X+16,165,11,Ink);
        Label(FString::Printf(TEXT("%.0f m left"),FMath::Max(0.,(Practice?Next:Course.DistanceM)-Station)),X+196,167,10,Muted);
        Box(X,207,306,51,Panel);
        const bool Flash=!Run.Splits.IsEmpty() && Run.Splits.Last()>0. && Run.Time-Run.Splits.Last()<7.;
        if (Flash && Course.SplitNames.IsValidIndex(Sector-1)) {
            Label(Course.SplitNames[Sector-1],X+16,222,11,Mint);
            const double T=Run.Splits.Last();
            const double D=Best.IsValidIndex(Sector-1)?T-Best[Sector-1]:0.;
            Label(Best.IsEmpty()?StageTime(T):FString::Printf(TEXT("%+.2f s"),D),X+178,220,13,D>0.?Amber:Mint);
        } else if (MissedStart) {
            Label(TEXT("Missed start   /   F3 to reset"),X+16,221,12,Amber);
        } else if (Practice && !Run.Started) {
            Label(Course.SplitNames[Run.PracticeGate],X+16,221,12,Mint);
            Label(TEXT("Start gate"),X+200,223,10,Ink);
        } else if (!Run.Started && !Best.IsEmpty()) {
            Label(TEXT("PERSONAL BEST"),X+16,223,10,Muted);
            Label(StageTime(Best.Last()),X+176,220,13,Mint);
        } else {
            Label(Name,X+16,222,12,Mint);
            Label(FString::Printf(TEXT("in %.0f m"),FMath::Max(0.,Next-Station)),X+201,224,10,Ink);
        }
        if (Run.Splits.Contains(0.)) {
            Box(X,262,306,34,Panel);
            Label(TEXT("Missed split   /   unranked"),X+16,270,10,Amber);
        }
        DrawHillPaceNote(Car,Scale,Width-22,Height+MenuBarHeight-22);
    }

    // Tachometer and slip warning stay in the same place on every camera.
    const float Y=Height-156;
    const float Rpm=Movement->GetEngineRotationSpeed();
    const int32 Gear=Movement->GetCurrentGear();
    const bool Sequential=!Movement->GetUseAutoGears();
    const bool Shift=Sequential && Gear>0 &&
        Gear<Movement->TransmissionSetup.ForwardGearRatios.Num() && Rpm>=Movement->TransmissionSetup.ChangeUpRPM;
    Box(22,Y,306,134,Panel);
    const float Revs=FMath::Clamp(Rpm/FMath::Max(1.f,Movement->EngineSetup.MaxRPM),0.f,1.f);
    for (int32 I=0; I<24; ++I)
        Box(38+I*11.5f,Y+14,9,6,I>=24*Revs ? Track : I>=21 ? Amber : Mint);
    Label(FString::Printf(TEXT("%03.0f"),FMath::Abs(Movement->GetForwardSpeed())*.036f),37,Y+22,33,Ink);
    Label(TEXT("km/h"),128,Y+49,11,Muted);
    Box(191,Y+35,62,32,Shift ? Amber : Track);
    Label(Shift ? TEXT("SHIFT") : Sequential ? TEXT("SEQ") : TEXT("AUTO"),Sequential && !Shift ? 209:201,Y+43,10,Shift?Panel:Ink);
    AddHitBox(FVector2D(191,Y+MenuBarHeight+35)*Scale,FVector2D(62,32)*Scale,TEXT("HillTransmission"),true);
    Label(Gear<0?TEXT("R"):Gear==0?TEXT("N"):FString::FromInt(Gear),262,Y+25,29,Shift?Amber:Mint);
    Label(FString::Printf(TEXT("%.0f RPM"),Rpm),39,Y+84,10,Ink);
    const float Slip=FMath::Max(Car.AxleScrub.X,Car.AxleScrub.Y);
    if (Slip>.13f) {
        const bool Front=Car.AxleScrub.X>=.8f*Slip,Rear=Car.AxleScrub.Y>=.8f*Slip;
        Label(Front&&Rear?TEXT("BOTH AXLES SLIPPING"):Rear?TEXT("REAR TIRES SLIPPING"):TEXT("FRONT TIRES SLIPPING"),142,Y+84,10,Amber);
    } else {
        Label(FString::Printf(TEXT("THR %.0f   BRK %.0f   STR %+.0f"),Car.Throttle*100,Car.Brake*100,Car.Steering*100),141,Y+84,9,Mint);
    }
    if (Sequential && !Run.Finished && !Run.HoldingRejoin && !Run.RejoinM.IsSet() &&
        (Gear==1 || Gear==-1) && Car.GetVelocity().Size2D()<35.) {
        Label(Gear==1 ? TEXT("Hold LT + push RS forward for reverse") :
            TEXT("RT   Back up     LT + RS back   1st"),39,Y+107,10,Mint);
    } else if (Car.bRaceHill && !Run.Finished && !Run.HoldingRejoin && !Run.RejoinM.IsSet()) {
        const auto& Reading=CastChecked<UCarMovement>(Movement)->PowerReading;
        const float Spool=Reading ? Reading->Read().X : 0.f;
        Label(FString::Printf(TEXT("HILL CLIMB CAR   /   TURBO SPOOL  %.0f%%"),100.f*Spool),39,Y+107,10,Muted);
    } else {
        Label(Run.Finished ? TEXT("Menu / Tab   Garage") : Run.HoldingRejoin ? TEXT("Brake held    /    RT or W to drive") :
            Run.RejoinM.IsSet() ? TEXT("D-pad Up / F3   Rejoin   +5 s") :
            Run.Started ? TEXT("F3   Recover     R   Restart") : TEXT("Cross the line to start the clock"),39,Y+107,10,Muted);
    }
    if (!Run.Finished && (Run.HoldingGrid || Practice)) {
        Box(22,Y-42,306,38,Panel);
        Label(Run.HoldingGrid ? (Practice ? TEXT("L3 / F4   Next gate      X / R   Full stage") :
            TEXT("L3 / F4   Practice from a split gate")) : TEXT("L3 / F4   Retry sector     X / R   Full stage"),38,Y-32,10,Mint);
    }
    if (Run.HoldingGrid && !Car.bWheelTelemetryOpen && Height>620) {
        Box(22,Y-128,306,82,Panel);
        Label(TEXT("W/S   Pedals      A/D   Steer      B / Q   Reverse"),38,Y-118,9,Ink);
        Label(Sequential ? TEXT("RS back + / fwd -      D-pad Down   Auto") :
            TEXT("RS back + / fwd -      D-pad Down   SEQ"),38,Y-96,9,Sequential?Mint:Ink);
        Label(TEXT("Y/C   Camera      X/R   Restart      Tab   Garage"),38,Y-74,9,Mint);
    }
}
