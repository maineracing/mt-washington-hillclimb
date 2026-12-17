#include "CarLab.h"
#include "CarRoadSurface.h"
#include "CornerRoad.h"
#include "SurfaceLab.h"
#include "CarVenues.h"
#include "CarDirtGround.h"
#include "ChaosVehicleWheel.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif
#include "CarHillFilm.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Canvas.h"
#include "Components/SplineComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "CanvasItem.h"
#include "Styling/CoreStyle.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Misc/ConfigCacheIni.h"
#include <initializer_list>

void ACarLabHUD::NotifyHitBoxClick(FName Name){
    Super::NotifyHitBoxClick(Name);
    if(PlayerOwner)if(auto* Car=Cast<ACarPawn>(PlayerOwner->GetPawn())){
#if PLATFORM_WINDOWS
        if (Car->WinWheel && Car->WinWheel->Click(*Car,Name)) return;
#endif
        if (Car->QuickPage!=ACarPawn::EQuickPage::Closed) { Car->QuickAction(Name); return; }
        if(Car->Study.Active()){
            if(Name==TEXT("EndStudy"))Car->EndSetupStudy();
            else if(Name==TEXT("ReplayPause"))Car->ToggleReplayPause();
            else if(Name==TEXT("ReplayRestart"))Car->RestartWheelReplay();
            return;
        }
        if(Car->SpringComparison.Active){if(Name==TEXT("EndComparison"))Car->EndSpringComparison();return;}
        if(Car->Tour.Active){if(Name==TEXT("EndTour"))Car->EndTour();return;}
        if(Name==TEXT("HillRejoin")){if(Car->Hill.RejoinM.IsSet())Car->RecoverHillClimb();return;}
        if(Name==TEXT("HillTransmission")){Car->ToggleTransmission();return;}
        if(Name==TEXT("LapGhost")){Car->ToggleLapGhost();return;}
        if(Name.ToString().StartsWith(TEXT("Menu")))Car->MenuAction(Name);
        else if(Car->bSetupOpen)Car->GarageAction(Name);
    }
}
void ACarLabHUD::DrawMenuBar(ACarPawn* C,float Scale,float Width){
    const FLinearColor Ink(.88,.93,.96,1),Muted(.46,.58,.66,1),Mint(.12,.83,.64,1);
    DrawRect(FLinearColor(.018,.032,.045,1),0,0,Width*Scale,MenuBarHeight*Scale);
    DrawRect(FLinearColor(.10,.18,.22,1),0,(MenuBarHeight-1)*Scale,Width*Scale,Scale);
    DrawText(TEXT("VEHICLE LAB"),Ink,22*Scale,6*Scale,GEngine->GetMediumFont(),.75f*Scale,false);
    DrawText(TEXT("LB/RB   A SELECT"),Muted,22*Scale,24*Scale,GEngine->GetMediumFont(),.62f*Scale,false);
    int32 ItemIndex=0;
    auto Item=[&](FName Name,const TCHAR* Label,float X,float W,bool Active,bool Exit=false){
        if(!Exit){const float Fit=FMath::Min(1.f,(Width-110.f)/1424.f);X*=Fit;W*=Fit;}
        const bool Focused=C->bControllerMenuOpen&&C->ControllerMenuSelection==ItemIndex;
        ++ItemIndex;
        const bool Review=Name==TEXT("MenuTelemetry");
        DrawRect(Review?FLinearColor(.035,.21,.19,1):Active?FLinearColor(.06,.25,.22,1):FLinearColor(.045,.08,.10,1),X*Scale,6*Scale,W*Scale,32*Scale);
        const float Inset=Review && W>130 ? 34.f : 10.f;
        if(Inset>10.f){
            const float Bars[]={7,15,10,19};
            for(int I=0;I<4;++I)DrawRect(Mint,(X+10+5*I)*Scale,(31-Bars[I])*Scale,3*Scale,Bars[I]*Scale);
        }
        float TW,TH;
        GetTextSize(Label,TW,TH,GEngine->GetMediumFont(),.75f);
        const float FontFit=FMath::Clamp((W-Inset-5)/FMath::Max(1.f,TW),.1f,1.f);
        DrawText(Label,Focused?FLinearColor(1,.78,.35,1):Exit?FLinearColor(1,.64,.57,1):Active||Review?Mint:Ink,
            (X+Inset)*Scale,(22-.5f*TH*FontFit)*Scale,GEngine->GetMediumFont(),.75f*Scale*FontFit,false);
        if(Active)DrawRect(Mint,X*Scale,36*Scale,W*Scale,2*Scale);
        if(Focused){
            const FLinearColor Gold(1,.78,.35,1);
            DrawRect(Gold,X*Scale,6*Scale,W*Scale,2*Scale);DrawRect(Gold,X*Scale,36*Scale,W*Scale,2*Scale);
            DrawRect(Gold,X*Scale,6*Scale,2*Scale,32*Scale);DrawRect(Gold,(X+W-2)*Scale,6*Scale,2*Scale,32*Scale);
        }
        AddHitBox(FVector2D(X,6)*Scale,FVector2D(W,32)*Scale,Name,true);
    };
    Item(TEXT("MenuGarage"),TEXT("GARAGE"),186,104,C->bSetupOpen&&!C->bHistoryOpen);
    Item(TEXT("MenuTracks"),TEXT("TRACKS   ESC"),296,141,!C->bSetupOpen && !C->IsAIDriving());
    Item(TEXT("MenuControls"),TEXT("CONTROLS   /"),443,153,false);
    Item(TEXT("MenuAI"),TEXT("TEST AI"),602,105,C->CircuitDriver==ECarCircuitDriver::Test&&!C->bBenchRunning);
    Item(TEXT("MenuLimit"),TEXT("LIMIT AI"),713,106,C->CircuitDriver==ECarCircuitDriver::Limit);
    Item(TEXT("MenuHistory"),TEXT("HISTORY"),825,105,C->bHistoryOpen);
    Item(TEXT("MenuTires"),TEXT("TIRES   F6"),936,113,C->bWheelTelemetryOpen&&!C->bHistoryOpen);
    Item(TEXT("MenuTelemetry"),TEXT("TELEMETRY"),1055,167,false);
    const bool Driving=!C->bSetupOpen && !C->IsAIDriving() && !C->bBenchRunning;
    Item(TEXT("MenuCockpit"),Driving?(C->DriveView==ECarDriveView::Cockpit?TEXT("CHASE VIEW"):TEXT("COCKPIT VIEW")):TEXT("HILL COCKPIT"),1228,188,false);
    Item(TEXT("MenuExit"),TEXT("EXIT"),Width-100,78,false,true);
}

void ACarLabHUD::DrawCornerHistory(const ACarPawn* Car,int32 Wheel,float X,float Y,float W,float H,float Scale,float MaxLoad){
    const double Now=Car->GetWorld()->GetTimeSeconds();
    const FLinearColor Load(.26,.90,.73),Spring(1,.66,.26),Grid(.13,.21,.23);
    for(int32 I=0;I<=5;++I)
        DrawLine((X+W*I/5)*Scale,Y*Scale,(X+W*I/5)*Scale,(Y+H)*Scale,Grid,Scale);
    DrawLine(X*Scale,(Y+H)*Scale,(X+W)*Scale,(Y+H)*Scale,Grid,Scale);
    const FWheelHistorySample* Prev=nullptr;
    auto TimeX=[&](double T){return (X+W*FMath::Clamp(1.+(T-Now)/5.,0.,1.))*Scale;};
    auto ValueY=[&](float Fraction){return (Y+H*(1-FMath::Clamp(Fraction,0.f,1.f)))*Scale;};
    for(const auto& S:Car->WheelHistory){
        if(Prev && S.Time-Prev->Time<.18 && S.Corners[Wheel].Valid && Prev->Corners[Wheel].Valid){
            const auto& A=Prev->Corners[Wheel];const auto& B=S.Corners[Wheel];
            DrawLine(TimeX(Prev->Time),ValueY(A.LoadN/MaxLoad),TimeX(S.Time),ValueY(B.LoadN/MaxLoad),Load,1.6f*Scale);
            DrawLine(TimeX(Prev->Time),ValueY(A.TravelUsed),TimeX(S.Time),ValueY(B.TravelUsed),Spring,1.5f*Scale);
        }
        Prev=&S;
    }
}

void ACarLabHUD::DrawWheelTelemetry(ACarPawn* Car,float Scale,float X,float Y,float Width){
    const FLinearColor Ink(.89,.94,.96),Muted(.55,.66,.72),Mint(.23,.86,.70),Gold(1,.70,.30);
    auto rect=[&](float Left,float Top,float W,float H,FLinearColor Color){
        DrawRect(Color,(X+Left)*Scale,(Y+Top)*Scale,W*Scale,H*Scale);
    };
    auto label=[&](const FString& Value,float Left,float Top,float Size,FLinearColor Color){
        DrawText(Value,Color,(X+Left)*Scale,(Y+Top)*Scale,GEngine->GetMediumFont(),Size*Scale,false);
    };
    FCarCornerReading Corners[4];
    float TotalLoad=0;
    bool Complete=true;
    for(int32 I=0;I<4;++I){
        Corners[I]=Car->ReadCorner(I);
        Complete &= Corners[I].Valid;
        TotalLoad+=Corners[I].LoadN;
    }
    float MaxLoad=6000.f;
    for(const auto& S:Car->WheelHistory)
        for(const auto& Wheel:S.Corners)MaxLoad=FMath::Max(MaxLoad,2000.f*FMath::CeilToFloat(Wheel.LoadN/2000.f));
    rect(0,0,Width,367,FLinearColor(.018,.033,.045,.98));
    rect(0,0,Width,2,Mint);
    label(TEXT("Tire telemetry"),14,8,1.35f,Ink);
    const auto& Aids=Car->DriverAids;
    const TCHAR* TC=Car->bSetupOpen || Aids.Traction!=ECarAssist::Auto ? FCarDriverAids::Label(Aids.Traction) :
        Car->UsesRaceCar() ? TEXT("High") : Car->HillCourse ? TEXT("Front") : TEXT("Off");
    label(FString::Printf(TEXT("%s   TC %s   ABS %s"),CarTires::Name(Car->TireType),TC,FCarDriverAids::Label(Aids.ABS)),166,15,.76f,Muted);
    label(Complete?TEXT("LIVE"):TEXT("WAITING"),Width-(Complete?44:65),15,.78f,Complete?Mint:Muted);
    const float CardW=(Width-34)/2;
    const TCHAR* Names[]={TEXT("FRONT LEFT"),TEXT("FRONT RIGHT"),TEXT("REAR LEFT"),TEXT("REAR RIGHT")};
    for(int32 I=0;I<4;++I){
        const auto& S=Corners[I];
        const float Left=12+(I%2)*(CardW+10), Top=42+(I/2)*136;
        rect(Left,Top,CardW,130,FLinearColor(.045,.075,.093,1));
        label(Names[I],Left+9,Top+5,.84f,Muted);
        DrawCornerHistory(Car,I,X+Left+9,Y+Top+84,CardW-18,38,Scale,MaxLoad);
        if(!S.Valid){label(TEXT("Awaiting physics"),Left+9,Top+31,.78f,Muted);continue;}
        if(!S.InContact)label(TEXT("AIR"),Left+CardW-31,Top+5,.74f,Gold);
        else if(Car->UsesRaceCar() && S.LoadN<1.f)label(TEXT("NO LOAD"),Left+CardW-58,Top+5,.74f,Gold);
        label(FString::Printf(TEXT("%.0f N"),S.LoadN),Left+9,Top+20,1.40f,Ink);
        if(Complete&&TotalLoad>UE_SMALL_NUMBER)
            label(FString::Printf(TEXT("%.0f%% load"),100*S.LoadN/TotalLoad),Left+CardW-65,Top+28,.82f,Mint);
        label(FString::Printf(TEXT("Spring %.1f cm"),S.CompressionCm),Left+9,Top+48,.84f,Ink);
        label(S.InContact?FString::Printf(TEXT("Slip %.1f°"),S.SlipDeg):TEXT("Slip —"),Left+CardW-61,Top+48,.82f,Muted);
        rect(Left+9,Top+72,CardW-18,4,FLinearColor(.11,.18,.21));
        rect(Left+9,Top+72,(CardW-18)*S.TravelUsed,4,S.TravelUsed>.95f?Gold:Mint);
    }
    label(TEXT("Past 5 s"),14,318,.85f,Ink);
    label(FString::Printf(TEXT("Load  0–%.0f kN"),MaxLoad/1000),92,318,.85f,Mint);
    label(TEXT("Travel  0–100%"),226,318,.85f,Gold);
    if (Car->UsesRaceCar() && Complete && TotalLoad>1.f) {
        const float FrontLoad=Corners[0].LoadN+Corners[1].LoadN;
        float Brake[2]={}, Drive[2]={};
        bool ABS=false;
        for (int I=0; I<4; ++I) {
            const auto& Wheel=Car->Movement()->GetWheelState(I);
            Brake[I/2]+=Wheel.BrakeTorque;
            Drive[I/2]+=FMath::Max(0.f,Wheel.DriveTorque);
            ABS|=Wheel.bABSActivated;
        }
        FString Balance=FString::Printf(TEXT("Front load %.0f%%"),100.f*FrontLoad/TotalLoad);
        if (Car->Brake>.05f && Brake[0]+Brake[1]>1.f)
            Balance+=FString::Printf(TEXT("     Front brake %.0f%%"),100.f*Brake[0]/(Brake[0]+Brake[1]));
        else if (Drive[0]+Drive[1]>1.f)
            Balance+=FString::Printf(TEXT("     Rear drive %.0f%%"),100.f*Drive[1]/(Drive[0]+Drive[1]));
        label(Balance,14,343,.78f,Ink);
        if (ABS) label(TEXT("ABS"),Width-40,343,.78f,Gold);
    } else label(TEXT("Tire temperature unavailable in this model"),14,343,.78f,Muted);
}
void ACarLabHUD::DrawHillPaceNote(const ACarPawn& Car, float Scale, float Right, float Bottom)
{
    const auto& Course = *Car.HillCourse;
    if (Car.Hill.Segment<0 || Car.Hill.Segment>=Course.Road.Num()-1) return;
    const double Station = Car.Hill.DistanceM;
    const int32 Index = Course.PaceNoteAt(Station);
    const auto* Note = Course.PaceNotes.IsValidIndex(Index) ? &Course.PaceNotes[Index] : nullptr;
    const auto* Next = Course.PaceNotes.IsValidIndex(Index+1) ? &Course.PaceNotes[Index+1] : nullptr;
    // Show linked calls together early enough to read the second one at speed.
    const double PreviewM = FMath::Clamp(Car.GetVelocity().Size2D()*.01*5., 55., 130.);
    const FVector Forward = Course.GetActorTransform().TransformVectorNoScale(
        (Course.Road[Car.Hill.Segment+1]-Course.Road[Car.Hill.Segment]).GetSafeNormal());
    const bool Downhill = FVector::DotProduct(Car.GetVelocity(),Forward)<-200.;
    const bool Rejoin = Car.Hill.RejoinM.IsSet();
    const bool FacingDownhill = Car.IsRaceHill() && !Car.Hill.OffRoad && !Car.bReverse &&
        Car.GetVelocity().Size2D()<250. && FVector::DotProduct(Car.GetActorForwardVector(),Forward)<-.35;
    const bool Calling = !Rejoin && !Car.Hill.OffRoad && !Downhill && !FacingDownhill;
    const bool Linked = Calling && Note && Next && Next->EntryM - Note->ExitM <= 45. && Next->EntryM - Station <= PreviewM;
    const float W = 306, H = Linked ? 135 : 101;
    const float X = Right-W, Y = Bottom-H;
    const FLinearColor Ink(.92,.96,.97), Muted(.64,.73,.77), Mint(.23,.9,.73), Amber(1,.70,.28);
    const FLinearColor Accent = Note && (Note->Bend==EHillBend::Tight || Note->Bend==EHillBend::Hairpin) ? Amber : Mint;
    auto Rect = [&](float L, float T, float Width, float Height, FLinearColor Color) {
        DrawRect(Color,(X+L)*Scale,(Y+T)*Scale,Width*Scale,Height*Scale);
    };
    auto Text = [&](const FString& S, float L, float T, FLinearColor Color, float Size) {
        FCanvasTextItem Item(FVector2D(X+L,Y+T)*Scale,FText::FromString(S),GEngine->GetMediumFont(),Color);
        Item.SlateFontInfo=FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),FMath::Max(7,FMath::RoundToInt(10.f*Size*Scale)));
        Canvas->DrawItem(Item);
    };
    Rect(0,0,W,H,FLinearColor(.008,.017,.027,.88));
    if (Rejoin) {
        Rect(0,0,4,H,Amber);
        Text(TEXT("OFF ROAD"),16,10,Amber,.92f);
        Text(FString::Printf(TEXT("%.2f km"),Car.Hill.RejoinM.GetValue()*.001),216,10,Muted,.92f);
        Text(TEXT("Rejoin where you left"),16,29,Ink,1.36f);
        Rect(15,60,W-30,31,Amber);
        Text(TEXT("D-pad Up  /  F3       REJOIN     +5 s"),29,67,FLinearColor(.01,.02,.03),1.f);
        AddHitBox(FVector2D(X+15,Y+60)*Scale,FVector2D(W-30,31)*Scale,TEXT("HillRejoin"),true);
        return;
    }
    Rect(0,0,4,H,Accent);
    Text(TEXT("CO-DRIVER"),16,10,Muted,.87f);
    if (Course.IsRallyStage()) {
        if (!Calling) {
            Text(Car.Hill.OffRoad ? TEXT("Rejoin the road") : TEXT("Wrong direction"),16,39,Amber,1.4f);
            return;
        }
        const double ToCall=FMath::Max(0.,(Note ? Note->EntryM : Course.DistanceM)-Station);
        Text(Note ? Note->RallyCall : FString(TEXT("Finish")),16,30,Ink,1.65f);
        Text(FString::Printf(TEXT("In %.0f m"),ToCall),16,66,ToCall<PreviewM ? Mint : Muted,1.1f);
        if (Linked) Text(FString(TEXT("Then  "))+Next->RallyCall,16,98,Ink,1.2f);
        return;
    }
    if (FacingDownhill) {
        Text(TEXT("Turn back uphill"),16,29,Ink,1.35f);
        Text(TEXT("1st gear   /   Full lock and full throttle"),16,56,Amber,.95f);
        Text(TEXT("Lift and straighten as you face uphill."),16,75,Muted,.9f);
        return;
    }
    if (!Calling) {
        Text(Car.Hill.OffRoad ? TEXT("Rejoin the road") : TEXT("Travelling downhill"),16,40,Ink,1.5f);
        return;
    }
    const double Remaining = (Note ? Note->EntryM : Course.DistanceM)-Station;
    if (Note) {
        const double SpeedMps = Car.GetVelocity().Size2D()*.01;
        const double GuideMps = Note->GuideKmh/3.6;
        const double BrakingM = FMath::Max(0., (SpeedMps*SpeedMps-GuideMps*GuideMps)/(2.*4.2));
        if (Remaining > FMath::Max(PreviewM, 2.*SpeedMps + BrakingM)) {
            Text(TEXT("Continue uphill"),16,34,Ink,1.45f);
            Text(FString::Printf(TEXT("%s in %d m"),*Note->Label(),5*FMath::CeilToInt(Remaining/5.)),16,70,Muted,.95f);
            return;
        }
    }
    const bool AtGrid = Note && !Car.Hill.Started && Station==0. && Remaining<=5.;
    const FString When = AtGrid ? TEXT("AT START") : Remaining<=0. ? (Note ? TEXT("IN TURN") : TEXT("AT FINISH")) :
        FString::Printf(TEXT("IN %d m"),5*FMath::CeilToInt(Remaining/5.));
    float TextW, TextH;
    GetTextSize(When,TextW,TextH,GEngine->GetMediumFont(),1.12f);
    Text(When,W-15-TextW,6,Accent,1.12f);
    if (!Note) {
        Text(TEXT("Summit finish"),16,41,Ink,1.55f);
        return;
    }

    // Draw the same manoeuvre mirrored for left turns. A hairpin points back down.
    Rect(16,38,52,49,FLinearColor(.055,.092,.11));
    auto Stroke = [&](FVector2D A, FVector2D B) {
        const float Sign = Note->Right ? 1.f : -1.f;
        DrawLine((X+42+Sign*A.X)*Scale,(Y+63+A.Y)*Scale,(X+42+Sign*B.X)*Scale,(Y+63+B.Y)*Scale,Accent,3.f*Scale);
    };
    FVector2D Tip, Prev;
    auto Path = [&](std::initializer_list<FVector2D> Points) {
        Tip = *Points.begin();
        for (auto It=Points.begin()+1; It!=Points.end(); ++It) { Prev=Tip; Tip=*It; Stroke(Prev,Tip); }
    };
    switch (Note->Bend) {
    case EHillBend::Easy:   Path({{-6,17},{-6,7},{-4,0},{6,-15}}); break;
    case EHillBend::Medium: Path({{-9,17},{-9,5},{-6,-3},{12,-15}}); break;
    case EHillBend::Tight:  Path({{-12,17},{-12,0},{-8,-9},{-1,-12},{15,-12}}); break;
    case EHillBend::Hairpin:Path({{-12,17},{-12,-4},{-8,-13},{0,-17},{8,-15},{13,-9},{13,7}}); break;
    }
    const FVector2D Back = (Prev-Tip).GetSafeNormal()*9.;
    const FVector2D Wing(-Back.Y*.65,Back.X*.65);
    Stroke(Tip,Tip+Back+Wing);
    Stroke(Tip,Tip+Back-Wing);
    Text(Note->Label(),81,31,Ink,1.75f);
    Text(FString::Printf(TEXT("Guide  %d km/h"),Note->GuideKmh),82,69,Muted,1.12f);
    if (Linked) {
        Rect(16,99,W-32,1,FLinearColor(.14,.22,.25));
        Text(TEXT("THEN"),16,109,Muted,.87f);
        Text(Next->Label(),81,104,Ink,1.15f);
        const FString NextDetail=FString::Printf(TEXT("%d m  ·  %d km/h"),
            5*FMath::CeilToInt((Next->EntryM-Station)/5.), Next->GuideKmh);
        GetTextSize(NextDetail,TextW,TextH,GEngine->GetMediumFont(),.82f);
        Text(NextDetail,W-15-TextW,108,Muted,.82f);
    }
}

void ACarLabHUD::DrawHUD(){
    Super::DrawHUD();if(!Canvas||!PlayerOwner)return;
    auto* C=Cast<ACarPawn>(PlayerOwner->GetPawn());if(!C)return;
    if (FCarHillFilm::Enabled()) return;
    if(C->Study.Active()){DrawSetupStudy(C);return;}
    if(C->SpringComparison.Active){if(!C->SpringComparison.Capture)DrawSpringComparison(C);return;}
    if(C->Tour.Active){DrawTour(C);return;}
#if PLATFORM_WINDOWS
    if (C->QuickPage!=ACarPawn::EQuickPage::Closed && C->WinWheel && !C->bTestMode)
        C->WinWheel->Tick(*C,false);
    if (C->WinWheel && C->WinWheel->Draw(*this,*C,Canvas->SizeX,Canvas->SizeY)) return;
#endif
    if (C->QuickPage!=ACarPawn::EQuickPage::Closed) { DrawQuickMenu(*C); return; }
    const float Scale=LayoutScale(Canvas->SizeX,Canvas->SizeY,C->bSetupOpen);
    const auto* Vehicle=C->Movement();
    if(Scale<=0 || !Vehicle || Vehicle->Wheels.Num()!=4) return;
    for(const auto& Wheel:Vehicle->Wheels) if(!IsValid(Wheel))return;
    if(!C->bSetupOpen && (!FMath::IsFinite(Vehicle->EngineSetup.MaxRPM) ||
        Vehicle->EngineSetup.MaxRPM<=0 || !FMath::IsFinite(Vehicle->GetEngineRotationSpeed())))return;
    const float Width=Canvas->SizeX/Scale,Height=Canvas->SizeY/Scale-MenuBarHeight;
    if(!C->bSetupOpen && (C->bLogWriteFailed || C->bLogDataLost || C->LogMarkerPending() || GetWorld()->GetTimeSeconds()-C->LogMarkerTime<1.6)) {
        DrawRect(FLinearColor(.015f,.035f,.045f,.96f),(Width/2-100)*Scale,55*Scale,200*Scale,32*Scale);
        DrawText(C->bLogDataLost ? TEXT("LOG INCOMPLETE") : C->bLogWriteFailed ? TEXT("LOG RETRYING") :
            C->LogMarkerPending() ? TEXT("EVENT PENDING") : FString::Printf(TEXT("EVENT   %03d   SAVED"),C->LogMarker),
            FLinearColor(1.f,.74f,.34f),(Width/2-80)*Scale,62*Scale,GEngine->GetMediumFont(),Scale);
    }
    // A small roof marker keeps the reference locatable over the player's
    // rear wing in chase view. Never point through the car to a ghost behind.
    if(C->Ghost.Visible){
        const FVector Reference(C->Ghost.Best.AtTime(C->Ghost.Clock).Position);
        FVector2D Screen;
        if(FVector::DotProduct(Reference-C->GetActorLocation(),C->GetActorForwardVector())>0 &&
            PlayerOwner->ProjectWorldLocationToScreen(Reference+FVector(0,0,190),Screen) && Screen.Y>MenuBarHeight*Scale){
            for(const int32 Side:{-1,1}){
                const float X=Screen.X+Side*6*Scale,Y=Screen.Y-5*Scale;
                DrawLine(X,Y,Screen.X,Screen.Y,FLinearColor(.015,.07,.08),4*Scale);
                DrawLine(X,Y,Screen.X,Screen.Y,FLinearColor(.32,1,.87),2*Scale);
            }
        }
    }
    float MouseX=0,MouseY=0;
    const bool HasMouse=PlayerOwner->GetMousePosition(MouseX,MouseY);
    const bool ShowBar=!C->OnLooseCourse() || C->bControllerMenuOpen || C->GetVelocity().Size2D()<80 ||
        (HasMouse && MouseY<(MenuBarHeight+52)*Scale);
    if (ShowBar) DrawMenuBar(C,Scale,Width);
    const FLinearColor Ink(.88,.93,.96,1),Muted(.46,.58,.66,1),Mint(.12,.83,.64,1),Amber(1,.68,.2,1),Panel(.025,.043,.06,.96);
    auto text=[&](const FString& S,float X,float Y,FLinearColor Color,float Size=1.f){DrawText(S,Color,X*Scale,(Y+MenuBarHeight)*Scale,GEngine->GetMediumFont(),Size*Scale,false);};
    auto box=[&](float X,float Y,float W,float H,FLinearColor Color){DrawRect(Color,X*Scale,(Y+MenuBarHeight)*Scale,W*Scale,H*Scale);};
    auto button=[&](FName Name,const FString& Label,float X,float Y,float W,float H,bool Primary=false,float LabelSize=.85f){
        const bool Hover=HasMouse && MouseX>=X*Scale && MouseX<(X+W)*Scale &&
            MouseY>=(Y+MenuBarHeight)*Scale && MouseY<(Y+MenuBarHeight+H)*Scale;
        box(X,Y,W,H,Hover?FLinearColor(.12f,.32f,.36f):Primary?FLinearColor(.06,.31,.27,1):FLinearColor(.07,.13,.17,1));
        float TW=0,TH=0;
        GetTextSize(Label,TW,TH,GEngine->GetMediumFont(),LabelSize);
        const float Fit=FMath::Min3(1.f,(W-10)/FMath::Max(TW,1.f),(H-4)/FMath::Max(TH,1.f));
        text(Label,X+(W-TW*Fit)*.5f,Y+(H-TH*Fit)*.5f,Primary?Mint:Ink,LabelSize*Fit);
        AddHitBox(FVector2D(X,Y+MenuBarHeight)*Scale,FVector2D(W,H)*Scale,Name,true);
    };
    if(C->bHistoryOpen&&C->bTraceOpen){if(C->bSkidTrace)DrawSkidpadTrace(C,Scale,Width,Height);else DrawBenchTrace(C,Scale,Width,Height);return;}
    if(C->bHistoryOpen){
        box(22,22,Width-44,Height-44,Panel);
        text(TEXT("EXPERIMENT HISTORY"),42,43,Ink,1.6f);
        text(FString::Printf(TEXT("%d SAVED RUNS  /  %s  /  UP-DOWN SELECT B"),C->BenchHistory.Num(),C->bHistoryIncludeBatch?TEXT("GARAGE + BATCH"):TEXT("GARAGE / LEGACY")),42,88,Mint,.8f);
        button(TEXT("History"),TEXT("RETURN TO GARAGE / H"),Width-280,43,236,40);
        const int Rows=FMath::Max(1,FMath::Min(12,int((Height-270)/46)));
        const int Start=FMath::Clamp(C->BenchHistorySelection-Rows/2,0,FMath::Max(0,C->BenchHistory.Num()-Rows));
        for(int I=Start;I<FMath::Min(Start+Rows,C->BenchHistory.Num());++I){
            const auto Run=C->BenchHistory[I];const auto Parameters=Run->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"));
            const float Y=148+(I-Start)*46;
            FString Origin;Run->TryGetStringField(TEXT("run_origin"),Origin);
            if(Origin.IsEmpty())Origin=TEXT("legacy");
            if(Run->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1"))Origin=Run->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign"))>0?TEXT("skid R"):TEXT("skid L");
            if(ACarPawn::IsBumpProtocol(Run->GetStringField(TEXT("protocol"))))Origin=Run->GetStringField(TEXT("protocol"))==TEXT("smooth_bump_lane_v1")?TEXT("smooth"):TEXT("sharp");
            const FString Label=FString::Printf(TEXT("%sZ  %.0f kg  %s"),*Run->GetStringField(TEXT("created_utc")).Mid(11,8),Parameters->GetNumberField(TEXT("mass_kg")),*Origin);
            button(FName(*FString::Printf(TEXT("HistoryRow%d"),I)),Label,42,Y,320,39,I==C->BenchHistorySelection);
        }
        button(TEXT("HistoryFilter"),TEXT("GARAGE / ALL RUNS / M"),42,Height-84,320,42);
        button(TEXT("HistoryPin"),TEXT("PIN B AS REFERENCE A / F"),400,Height-84,290,42);
        button(TEXT("HistoryLoad"),TEXT("LOAD B SETUP IN GARAGE / G"),710,Height-84,300,42,true);
        button(TEXT("Trace"),TEXT("WAVEFORMS / V"),1030,Height-84,Width-1074,42);
        const auto A=C->BenchReference,B=C->SelectedBenchResult();
        if(!A.IsValid()||!B.IsValid()){
            text(TEXT("No experiments in this view. Run a test with T or include batch results with M."),400,180,Muted,.9f);
            return;
        }
        auto identity=[&](const TSharedPtr<FJsonObject>& Result,float X,const TCHAR* Label){
            const auto P=Result->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"));
            const FString Protocol=Result->GetStringField(TEXT("protocol"));
            text(FString(Label)+(Protocol==TEXT("skidpad_v1")?(Result->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign"))>0?TEXT(" / SKIDPAD RIGHT"):TEXT(" / SKIDPAD LEFT")):Protocol==TEXT("smooth_bump_lane_v1")?TEXT(" / SMOOTH"):Protocol==TEXT("bump_lane_v1")?TEXT(" / SHARP"):TEXT(" / STRAIGHT")),X,151,Mint,1.f);
            text(Result->GetStringField(TEXT("created_utc")).Left(19).Replace(TEXT("T"),TEXT(" "))+TEXT(" UTC"),X,184,Muted,.8f);
            text(FString::Printf(TEXT("%.0f kg  /  %.0f%% FRONT  /  CG Z %.0f cm"),P->GetNumberField(TEXT("mass_kg")),P->GetNumberField(TEXT("front_weight_fraction"))*100,P->GetNumberField(TEXT("cg_height_cm"))),X,214,Ink,.8f);
            text(FString::Printf(TEXT("Springs F/R %.0f / %.0f N/m"),P->GetNumberField(TEXT("front_spring_n_m")),P->GetNumberField(TEXT("rear_spring_n_m"))),X,241,Muted,.75f);
            text(FString::Printf(TEXT("Damping F/R %.2f / %.2f"),P->GetNumberField(TEXT("front_damping_ratio")),P->GetNumberField(TEXT("rear_damping_ratio"))),X,267,Muted,.75f);
        };
        identity(A,400,TEXT("REFERENCE A"));identity(B,Width-510,TEXT("SELECTED B"));
        FString Reason;const bool Comparable=C->AreBenchResultsComparable(A,B,Reason);
        text(Reason,400,310,Comparable?Mint:Amber,.78f);
        const float AX=Width-700,BX=Width-475,DX=Width-245;
        text(TEXT("MEASURED RESULT"),400,358,Muted,.85f);text(TEXT("A"),AX,358,Mint,.85f);text(TEXT("B"),BX,358,Mint,.85f);text(TEXT("B - A"),DX,358,Muted,.85f);
        const auto AM=A->GetObjectField(TEXT("metrics")),BM=B->GetObjectField(TEXT("metrics"));
        const bool SameProtocol=A->GetStringField(TEXT("protocol"))==B->GetStringField(TEXT("protocol"));
        const bool BumpMetrics=ACarPawn::IsBumpProtocol(B->GetStringField(TEXT("protocol")));
        const bool SkidMetrics=B->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1");
        const TCHAR* StraightKeys[]={TEXT("zero_to_40_kmh_s"),TEXT("braking_distance_m"),TEXT("brake_entry_speed_kmh"),TEXT("bounce_recovery_s"),TEXT("bounce_peak_below_rest_cm"),TEXT("measured_front_weight_fraction"),TEXT("static_total_load_n")};
        const TCHAR* StraightLabels[]={TEXT("0-40 km/h  /  s"),TEXT("Braking distance  /  m"),TEXT("Brake entry  /  km/h"),TEXT("Bounce recovery  /  s"),TEXT("Bounce undershoot  /  cm"),TEXT("Measured front weight  /  %"),TEXT("Total static support  /  N")};
        const TCHAR* BumpKeys[]={TEXT("vertical_acceleration_filtered_peak_m_s2"),TEXT("vertical_acceleration_filtered_rms_m_s2"),TEXT("body_heave_peak_cm"),TEXT("pitch_excursion_peak_deg"),TEXT("corner_travel_range_max_cm"),TEXT("corner_contact_loss_max_s"),TEXT("speed_error_max_kmh")};
        const TCHAR* BumpLabels[]={TEXT("Filtered vertical peak / m/s2"),TEXT("Filtered vertical RMS / m/s2"),TEXT("Body heave peak / cm"),TEXT("Pitch excursion / deg"),TEXT("Max wheel travel range / cm"),TEXT("Max contact loss / s"),TEXT("Speed error max / km/h")};
        const TCHAR* SkidKeys[]={TEXT("speed_mean_kmh"),TEXT("lateral_acceleration_inward_mean_m_s2"),TEXT("yaw_rate_inward_mean_deg_s"),TEXT("front_roadwheel_angle_inward_mean_deg"),TEXT("roll_excursion_mean_deg"),TEXT("body_sideslip_inward_mean_deg"),TEXT("radial_error_rms_m")};
        const TCHAR* SkidLabels[]={TEXT("Mean speed / km/h"),TEXT("Inward lateral acceleration / m/s2"),TEXT("Inward yaw rate / deg/s"),TEXT("Inward front roadwheel angle / deg"),TEXT("Signed roll excursion / deg"),TEXT("Inward body sideslip / deg"),TEXT("DRIVER radial error RMS / m")};
        const float MetricPitch=FMath::Clamp((Height-615)/6.f,16.f,38.f);
        const float MetricFont=FMath::Min(.85f,MetricPitch/25.f);
        for(int I=0;I<7;++I){
            const float Y=400+I*MetricPitch;const double Multiplier=!BumpMetrics&&!SkidMetrics&&I==5?100:1;double AV=0,BV=0;
            const TCHAR* Key=SkidMetrics?SkidKeys[I]:BumpMetrics?BumpKeys[I]:StraightKeys[I];
            const bool HasA=SameProtocol&&AM->TryGetNumberField(Key,AV),HasB=BM->TryGetNumberField(Key,BV);
            text(SkidMetrics?SkidLabels[I]:BumpMetrics?BumpLabels[I]:StraightLabels[I],400,Y,Ink,MetricFont);
            text(HasA?FString::Printf(TEXT("%.3f"),AV*Multiplier):TEXT("unavailable"),AX,Y,Ink,MetricFont);
            text(HasB?FString::Printf(TEXT("%.3f"),BV*Multiplier):TEXT("unavailable"),BX,Y,Ink,MetricFont);
            text(Comparable&&HasA&&HasB?FString::Printf(TEXT("%+.3f"),(BV-AV)*Multiplier):TEXT("-"),DX,Y,Comparable?Mint:Muted,MetricFont);
        }
        text(TEXT("SETUP CHANGES"),400,Height-180,Muted,.8f);
        text(C->DescribeSetupDifferences(A->GetObjectField(TEXT("setup")),B->GetObjectField(TEXT("setup"))),400,Height-156,Ink,.8f);
        text(TEXT("Deltas are observations of this model. Each run retains its full setup and protocol."),400,Height-124,Muted,.74f);
        return;
    }
    if(C->bSetupOpen){
        box(22,22,360,Height-44,Panel);box(22,22,4,Height-44,Mint);
        static const FString VersionLabel=[](){
            FString Version;
            GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),TEXT("ProjectVersion"),Version,GGameIni);
            return FString(TEXT("VEHICLE LAB  /  "))+Version;
        }();
        text(VersionLabel,42,38,Mint,.9f);
        text(TEXT("SETUP GARAGE"),42,67,Ink,1.65f);
        text(TEXT("CAR SETUP    /    Select a setting for tips"),42,111,Muted,.8f);
        const float RowHeight=FMath::Min(31.f,(Height-307)/ACarPawn::GarageRowCount);
        for(int i=0;i<ACarPawn::GarageRowCount;++i){
            const float Y=151+i*RowHeight+(i>=ACarPawn::TractionRow?23.f:0.f)+(i>=ACarPawn::EngineVolumeRow?23.f:0.f);
            if(i==ACarPawn::TractionRow)text(TEXT("DRIVER AIDS"),44,Y-20,Mint,.72f);
            if(i==ACarPawn::EngineVolumeRow)text(TEXT("AUDIO"),44,Y-20,Mint,.72f);
            if(i==C->SetupRow)box(36,Y-3,332,RowHeight-2,FLinearColor(.055,.15,.16,1));
            const FString Value=C->SetupValue(i);
            AddHitBox(FVector2D(38,Y+MenuBarHeight-2)*Scale,FVector2D(150,RowHeight-2)*Scale,FName(*FString::Printf(TEXT("Tip%d"),i)),true);
            if(i==C->BiasRow && C->FrontBiasPct)
                AddHitBox(FVector2D(190,Y+MenuBarHeight-1)*Scale,FVector2D(99,RowHeight-3)*Scale,TEXT("BiasAuto"),true);
            text(C->SetupName(i),44,Y+3,Ink,.8f);
            if(i==C->BiasRow && C->FrontBiasPct){
                box(190,Y-1,99,RowHeight-3,FLinearColor(.06f,.22f,.22f));
                float SplitWidth=0,SplitHeight=0;
                GetTextSize(Value,SplitWidth,SplitHeight,GEngine->GetMediumFont(),.72f);
                text(Value,194,Y+3,Mint,.72f*FMath::Min(1.f,50.f/FMath::Max(1.f,SplitWidth)));
                text(TEXT("AUTO"),247,Y+3,Ink,.64f);
            }else text(Value,196,Y+3,Value==TEXT("Off") ? Amber : Mint,.8f);
            button(FName(*FString::Printf(TEXT("Dec%d"),i)),TEXT("-"),292,Y-1,32,RowHeight-3);
            button(FName(*FString::Printf(TEXT("Inc%d"),i)),TEXT("+"),331,Y-1,32,RowHeight-3);
        }
        text(TEXT("Shift 5x mass / springs    A circuit    Y hill"),42,Height-103,Muted,.72f);
        text(C->SetupTip(C->SetupRow),42,Height-78,Muted,.69f);
        button(TEXT("History"),TEXT("HISTORY / H"),42,Height-51,150,25,false,.65f);
        button(TEXT("HistoryPin"),TEXT("PIN LAST AS A / F"),202,Height-51,160,25,true,.65f);
        const float X=Width-342;
        auto RY=[&](float Y){return 22+(Y-22)*FMath::Min(1.f,(Height-44)/856.f);};
        box(X,22,320,Height-44,Panel);
        const bool Modified=C->SetupModified();
        text(Modified?TEXT("UNSAVED CHANGES"):TEXT("SETUP LIBRARY"),X+20,RY(41),
            Modified?Amber:Mint,Modified?.76f:.95f);
        button(TEXT("MenuHelp"),TEXT("SETUP HELP"),X+180,RY(34),130,28,false,.72f);
        button(TEXT("MenuSetups"),TEXT("BROWSE SETUPS  /  INS"),X+20,RY(76),186,40,true,.76f);
        button(TEXT("Slot"),FString::Printf(TEXT("SLOT %d / N"),C->SetupSlot+1),X+212,RY(76),98,40,false,.76f);
        button(TEXT("Save"),TEXT("SAVE  /  K"),X+20,RY(126),140,40);
        button(TEXT("Load"),TEXT("LOAD  /  L"),X+170,RY(126),140,40);
        button(TEXT("Baseline"),TEXT("BASELINE / O"),X+20,RY(176),140,40);
        button(TEXT("MenuPresets"),TEXT("PRESETS"),X+170,RY(176),140,40,true);
        text(TEXT("TEST THE CAR"),X+20,RY(246),Mint,.95f);
        button(TEXT("Human"),TEXT("CIRCUIT / ENTER"),X+20,RY(280),140,46,true,.78f);
        button(TEXT("MenuRallyStart"),TEXT("MINI RALLY / F1"),X+170,RY(280),140,46,true,.78f);
        button(TEXT("AI"),TEXT("TEST AI  /  I"),X+20,RY(337),140,46,true);
        button(TEXT("Limit"),TEXT("LIMIT AI  /  2"),X+170,RY(337),140,46,true);
        button(TEXT("Pad"),TEXT("LAB / P"),X+20,RY(394),75,40,false,.74f);
        button(TEXT("MenuDirt"),TEXT("DIRT / 3"),X+101,RY(394),94,40,true,.74f);
        button(TEXT("MenuWinter"),TEXT("WINTER / 4"),X+201,RY(394),109,40,true,.74f);
        text(TEXT("DESIGN & PRESENTATION"),X+20,RY(463),Mint,.95f);
        button(TEXT("Export"),TEXT("EXPORT DESIGN / E"),X+20,RY(496),140,32,false,.65f);
        button(TEXT("SpringCompare"),TEXT("EAST BEND / F7"),X+170,RY(496),140,32,true,.65f);
        button(TEXT("Tour"),TEXT("WATCH WALKTHROUGH  /  F10"),X+20,RY(549),290,40,true);
        button(TEXT("SkidCompare"),TEXT("SKIDPAD A/B / F8"),X+20,RY(598),140,30,true,.64f);
        button(TEXT("WheelReplay"),TEXT("BUMP REPLAY / F9"),X+170,RY(598),140,30,true,.64f);
        if(C->bWheelTelemetryOpen){
            DrawWheelTelemetry(C,Scale,402,MenuBarHeight+22,Width-764);
        }else if(Width>1180){
            const auto Loads=C->ExpectedStaticLoadsN();
            box(402,22,Width-764,148,Panel);
            text(TEXT("SETUP ESTIMATES  /  LEVEL GROUND"),420,40,Mint,.85f);
#if PLATFORM_WINDOWS
            button(TEXT("WinWheelOpen"),TEXT("WHEEL & PEDALS  /  F2"),Width-588,34,206,36,true,.78f);
#endif
            if (Width>=1350) {
                const float TireX=Width-656;
                text(TEXT("TIRES"),TireX,44,Mint,.82f);
                for (int32 I=0; I<int32(ECarTire::Count); ++I) {
                    const ECarTire Type=ECarTire(I);
                    button(FName(*FString::Printf(TEXT("FitTire%d"),I)),CarTires::Name(Type),
                        TireX+93*I,82,88,34,C->TireType==Type,.85f);
                }
                text(CarTires::Description(C->TireType),TireX,131,Ink,.73f);
            }
            text(FString::Printf(TEXT("FL / FR   %.0f / %.0f N"),Loads[0],Loads[1]),420,67,Ink,.85f);
            text(FString::Printf(TEXT("RL / RR   %.0f / %.0f N"),Loads[2],Loads[3]),420,91,Ink,.85f);
            text(FString::Printf(TEXT("Approx. frequency F/R   %.2f / %.2f Hz"),C->EstimatedAxleFrequencyHz(true),C->EstimatedAxleFrequencyHz(false)),420,115,Ink,.8f);
            bool TravelExceeded=false;
            for(int I=0;I<4;++I)TravelExceeded|=Loads[I]/(I<2?C->FrontSpringRate:C->RearSpringRate)*100>C->SuspensionMaxRaiseCm+C->SuspensionMaxDropCm;
            text(TravelExceeded?TEXT("Static compression exceeds available trace travel."):TEXT("Linear spring estimate; coupled body modes differ."),420,141,TravelExceeded?Amber:Muted,.68f);
        }
        text(TEXT("EXPERIMENTS / SKID: Z RIGHT, X LEFT"),X+20,RY(638),Mint,.75f);
        button(TEXT("Bench"),TEXT("LINE/T"),X+20,RY(667),65,44,true,.62f);
        button(TEXT("BumpTest"),TEXT("SHARP/U"),X+95,RY(667),65,44,true,.62f);
        button(TEXT("SmoothTest"),TEXT("SMOOTH/Y"),X+170,RY(667),65,44,true,.62f);
        button(TEXT("SkidpadTest"),TEXT("SKID/Z"),X+245,RY(667),65,44,true,.62f);
        if(C->LastBenchResult.IsValid()){
            const auto Result=C->LastBenchResult;
            const auto Metrics=Result->GetObjectField(TEXT("metrics"));
            auto metric=[&](const TCHAR* Key,const TCHAR* Unit){double V=0;return Metrics->TryGetNumberField(Key,V)?FString::Printf(TEXT("%.2f %s"),V,Unit):FString(TEXT("unavailable"));};
            const auto SavedSetup=Result->GetObjectField(TEXT("setup"))->GetObjectField(TEXT("parameters"));
            const double Mass=SavedSetup->GetNumberField(TEXT("mass_kg"));
            const bool IsBump=ACarPawn::IsBumpProtocol(Result->GetStringField(TEXT("protocol")));
            const bool IsSkid=Result->GetStringField(TEXT("protocol"))==TEXT("skidpad_v1");
            const float Pitch=FMath::Clamp((Height-RY(710)-58)/5,16.f,22.f),Font=FMath::Clamp(Pitch/22,.85f,1.f);
            const float Y=RY(710);
            text(TEXT("RECORDED ")+Result->GetStringField(TEXT("created_utc")).Mid(11,8)+TEXT("Z / ")+Result->GetStringField(TEXT("run_id")).Left(8),X+20,Y,Muted,.63f*Font);
            text(FString::Printf(TEXT("%s / %.0f kg / %s"),IsSkid?(Result->GetObjectField(TEXT("conditions"))->GetNumberField(TEXT("turn_sign"))>0?TEXT("SKID R"):TEXT("SKID L")):IsBump?(Result->GetStringField(TEXT("protocol"))==TEXT("smooth_bump_lane_v1")?TEXT("SMOOTH"):TEXT("SHARP")):TEXT("STRAIGHT"),Mass,Result->GetBoolField(TEXT("completed"))?TEXT("COMPLETE"):TEXT("INCOMPLETE")),X+20,Y+Pitch,Muted,.72f*Font);
            text(FString::Printf(TEXT("Springs F/R %.0f / %.0f N/m"),SavedSetup->GetNumberField(TEXT("front_spring_n_m")),SavedSetup->GetNumberField(TEXT("rear_spring_n_m"))),X+20,Y+2*Pitch,Muted,.61f*Font);
            text(IsSkid?TEXT("Mean lateral   ")+metric(TEXT("lateral_acceleration_inward_mean_m_s2"),TEXT("m/s2")):IsBump?TEXT("Vertical peak  ")+metric(TEXT("vertical_acceleration_filtered_peak_m_s2"),TEXT("m/s2")):TEXT("0-40 km/h     ")+metric(TEXT("zero_to_40_kmh_s"),TEXT("s")),X+20,Y+3*Pitch,Ink,.8f*Font);
            text(IsSkid?TEXT("Mean steer     ")+metric(TEXT("front_roadwheel_angle_inward_mean_deg"),TEXT("deg")):IsBump?TEXT("Vertical RMS   ")+metric(TEXT("vertical_acceleration_filtered_rms_m_s2"),TEXT("m/s2")):TEXT("Brake distance   ")+metric(TEXT("braking_distance_m"),TEXT("m")),X+20,Y+4*Pitch,Ink,.8f*Font);
            text(IsSkid?TEXT("Driver RMS     ")+metric(TEXT("radial_error_rms_m"),TEXT("m")):IsBump?TEXT("Contact loss  ")+metric(TEXT("corner_contact_loss_max_s"),TEXT("s")):TEXT("Bounce recovery  ")+metric(TEXT("bounce_recovery_s"),TEXT("s")),X+20,Y+5*Pitch,Ink,.8f*Font);
        }else{
            text(TEXT("Settle, bounce, 0-40 km/h, then brake."),X+20,RY(720),Muted,.72f);
            text(TEXT("Results retain the exact setup and protocol."),X+20,RY(746),Muted,.68f);
        }
        const float StageW=Width-764;
        const bool StackStage=StageW<510.f;
        const float StageH=StackStage?100.f:72.f, StageY=Height-109.f-StageH;
        box(402,StageY,StageW,StageH,Panel);
        box(402,StageY,4,StageH,Mint);
        button(TEXT("HillProfile"),FString::Printf(TEXT("CAR  /  %s  >"),C->SelectedCarName()),
            418,StageY+4,158,26,C->bRaceHill,.68f);
        const float GearX=StackStage ? 402.f+StageW-174.f : 418.f;
        const float GearY=StageY+(StackStage ? 10.f : 33.f);
        button(TEXT("HillTransmission"),C->bHillSequential ? TEXT("GEARBOX   /   SEQUENTIAL") : TEXT("GEARBOX   /   AUTOMATIC"),
            GearX,GearY,158,31,C->bHillSequential,.70f);
        const float ButtonW=FMath::Min(150.f,(StageW-42.f)*.5f);
        const float ButtonX=StackStage?418.f:402.f+StageW-2*ButtonW-24.f;
        const float ButtonY=StageY+(StackStage?57.f:17.f);
        button(TEXT("HillChase"),TEXT("START IN CHASE VIEW"),ButtonX,ButtonY,ButtonW,36,true,.75f);
        button(TEXT("HillCockpit"),TEXT("START IN COCKPIT"),ButtonX+ButtonW+8,ButtonY,ButtonW,36,true,.75f);
        box(402,Height-99,Width-764,77,Panel);
        TArray<FString> Words;C->GarageMessage.ParseIntoArray(Words,TEXT(" "),true);FString MessageLine;float MessageY=Height-84;
        for(const auto& Word:Words){
            FString Next=MessageLine.IsEmpty()?Word:MessageLine+TEXT(" ")+Word;
            float TW=0,TH=0;
            GetTextSize(Next,TW,TH,GEngine->GetMediumFont(),.7f);
            if(TW>Width-796 && !MessageLine.IsEmpty()){
                if(MessageY+20>Height-44){MessageLine+=TEXT("...");break;}
                text(MessageLine,418,MessageY,Mint,.7f);
                MessageY+=20;
                Next=Word;
            }
            MessageLine=MoveTemp(Next);
        }
        text(MessageLine,418,MessageY,Mint,.7f);
        return;
    }
    if (C->HillCourse) {
        DrawHillStage(*C,Scale,Width,Height);
        if (C->bWheelTelemetryOpen) DrawWheelTelemetry(C,Scale,22,MenuBarHeight+22,388);
        return;
    }
    if (C->OnLooseCourse()) {
        const auto* Movement=C->Movement();
        const float Speed=C->GetVelocity().Size2D()*.036f;
        const FLinearColor Slate(.008f,.015f,.022f,.78f),Fire(1.f,.27f,.055f);
        const float X=28,Top=Height-155,Dash=Width-284,Upper=ShowBar?18.f:18.f-MenuBarHeight;
        box(X,Top,274,128,Slate);
        box(X,Top,4,128,Fire);
        if(C->bDirtPad && C->bSurfaceSite) {
            #include "SurfaceHUD.inl"
        } else if(C->bDirtPad) {
            box(X,Upper,322,74,Slate);
            box(X,Upper,4,74,Fire);
            text(C->OnSnow()?TEXT("DIRT PAD / WINTER"):TEXT("DIRT PAD / SUMMER"),X+16,Upper+10,Ink,.96f);
            const auto& W=Movement->GetWheelState(0);
            const bool Soil=W.PhysMaterial.IsValid() && W.PhysMaterial->GetFName()==CarRoadSurface::Soil();
            bool Wet=false,Grounded=false;
            for(int I=0;I<Movement->Wheels.Num();++I) {
                const auto& Tire=Movement->GetWheelState(I);
                Wet|=Tire.bInContact && DirtGround::Wetness(Tire.ContactPoint)>.015f;
                Grounded|=Tire.bInContact;
            }
            text(!Grounded?TEXT("AIR"):C->OnSnow()?(Wet?TEXT("ICE"):TEXT("SNOW")):Wet?TEXT("WATER"):Soil?TEXT("SOIL"):TEXT("GRAVEL"),
                X+214,Upper+12,Wet?FLinearColor(.3f,.8f,1.f):Soil?Amber:Mint,.93f);
            text(FString::Printf(TEXT("%s   /   %s tires   /   %s"),C->UsesRaceCar()?C->SelectedCarName():TEXT("Lab"),
                CarTires::Name(C->TireType),CarTires::BalanceName(C->DirtBalance)),X+16,Upper+43,Muted,.91f);
            text(TEXT("TIRE SLIP ANGLE"),X+16,Top+12,Muted,.85f);
            for(int I=0;I<2;++I) {
                const float Slip=Speed<3 ? 0 : .5f*(C->ReadCorner(2*I).SlipDeg+C->ReadCorner(2*I+1).SlipDeg);
                const float Y=Top+45+I*38;
                const FLinearColor Color=I?Amber:Mint;
                text(I?TEXT("REAR"):TEXT("FRONT"),X+16,Y,Ink,.82f);
                box(X+76,Y+4,116,9,Panel);
                box(X+76,Y+4,116*FMath::Min(1.f,Slip/20.f),9,Color);
                text(FString::Printf(TEXT("%.1f deg"),Slip),X+201,Y,Color,.82f);
            }
            // Fixed orientation keeps both identical layouts easy to compare.
            const float CX=Width-144,CY=Upper+99;
            const FLinearColor Blue(.23f,.69f,1.f);
            box(CX-116,Upper,232,201,Slate);
            text(C->OnSnow()?TEXT("SNOW   /   2 IN"):TEXT("GRAVEL"),CX-95,Upper+9,Blue,.82f);
            text(C->OnSnow()?TEXT("ICE"):TEXT("SOIL"),CX+60,Upper+9,C->OnSnow()?Ink:Amber,.82f);
            auto MapLine=[&](float AX,float AY,float BX,float BY,FLinearColor Color,float Weight=1.4f) {
                DrawLine((CX+AX)*Scale,(CY+AY+MenuBarHeight)*Scale,(CX+BX)*Scale,(CY+BY+MenuBarHeight)*Scale,Color,Weight*Scale);
            };
            for(int Side:{-1,1}) {
                const FLinearColor Color=Side>0 && !C->OnSnow()?Amber:Blue;
                box(CX-96,CY+(Side>0?0:-66),192,66,FLinearColor(Color.R,Color.G,Color.B,.115f));
                MapLine(-80,Side*57,80,Side*57,Color);
                for(int J=-8;J<=8;++J)box(CX+J*8-1,CY+Side*9-1,2,2,Color);
                for(float Center:{-14.f,22.f}) for(int I=0;I<24;++I) {
                    const float A=I*PI/12,B=(I+1)*PI/12;
                    MapLine(Center+18*FMath::Cos(A),Side*33+16*FMath::Sin(A),
                        Center+18*FMath::Cos(B),Side*33+16*FMath::Sin(B),Color);
                }
            }
            const float JX=.4*DirtGround::LipX,JY=.35*DirtGround::JumpY;
            MapLine(JX-10,JY,JX,JY,Fire,2.6f);
            for(int Side:{-1,1})MapLine(JX-4,JY+Side*3,JX,JY,Fire,2.6f);
            for(const auto& Pool:DirtGround::Pools) {
                box(CX+.4*Pool.X-4,CY+.35*Pool.Y-2.5,8,5,C->OnSnow()?Ink:FLinearColor(.12f,.83f,1.f));
            }
            for(int I=0;I<24;++I) {
                const float A=I*PI/12,B=(I+1)*PI/12;
                MapLine(66+15*FMath::Cos(A),32+13*FMath::Sin(A),66+15*FMath::Cos(B),32+13*FMath::Sin(B),FLinearColor(1,.85,.12),2.6f);
            }
            if(!IsValid(C->DirtSite))return;
            const FVector Local=C->GetActorLocation()-C->DirtSite->GetActorLocation();
            const FVector Forward=C->GetActorForwardVector();
            const float U=Local.X*.004,V=Local.Y*.0035;
            box(CX+U-3,CY+V-3,6,6,Ink);
            MapLine(U,V,U+Forward.X*11,V+Forward.Y*11,Ink,2.5f);
            const FString AirTime=C->FlightTime>.1f ? FString::Printf(TEXT("Air time     %.2f s"),C->FlightTime) :
                C->LastFlight>0 ? FString::Printf(TEXT("Best air     %.2f s"),C->LastFlight) : FString(TEXT("R   Reset       Ins   Setups"));
            text(AirTime,CX-92,Upper+174,Muted,.86f);
            box(CX-116,Upper+202,232,31,Slate);
            button(TEXT("MenuJump"),TEXT("JUMP  /  5"),CX-116,Upper+202,104,31,true,.78f);
            text(TEXT("BANK  15 deg"),CX+10,Upper+209,FLinearColor(1,.85,.12),.79f);
        } else {
        const auto* Route=C->CircuitRoute();
        if(!IsValid(Route))return;
        const float Length=Route->GetSplineLength();
        if(!FMath::IsFinite(Length) || Length<=0)return;
        auto MapPoint=[&](float Fraction){
            const FVector P=Route->GetLocationAtDistanceAlongSpline(Length*Fraction,ESplineCoordinateSpace::Local);
            return FVector2D(X+51+P.X*.005f,Top+14+P.Y*.005f);
        };
        const auto& Rally=FCarVenueRegistry::Get().Base(ECarRouteSource::Rally);
        FVector2D A=MapPoint(0);
        for(int I=1;I<=128;++I){
            const float U=I/128.f;
            const FVector2D B=MapPoint(U);
            DrawLine(A.X*Scale,(A.Y+MenuBarHeight)*Scale,B.X*Scale,(B.Y+MenuBarHeight)*Scale,
                U>Rally.SoilStartPct/100.f && U<=Rally.SoilEndPct/100.f ? Amber : Muted,2.5f*Scale);
            A=B;
        }
        const FVector2D Here=MapPoint(C->TrackProgress);
        box(A.X-1,A.Y-5,2,10,Ink);
        box(Here.X-4,Here.Y-4,8,8,Mint);
        int Dirt=0,Gravel=0;
        for(int I=0;I<Movement->Wheels.Num();++I){
            const auto& W=Movement->GetWheelState(I);
            if(!W.bInContact || !W.PhysMaterial.IsValid())continue;
            if(W.PhysMaterial->GetFName()==CarRoadSurface::Soil())++Dirt;
            if(W.PhysMaterial->GetFName()==CarRoadSurface::Gravel())++Gravel;
        }
        text(Dirt ? (Gravel?TEXT("MIXED"):TEXT("DIRT")) : (Gravel?TEXT("GRAVEL"):TEXT("AIR")),
            X+190,Top+30,Dirt?Amber:Ink,.93f);
        text(FString::Printf(TEXT("%.0f m"),Length*C->TrackProgress*.01),X+190,Top+60,Mint,.83f);
        text(TEXT("F3  REJOIN"),X+190,Top+93,Muted,.71f);
        box(X,Upper,274,64,Slate);
        box(X,Upper,4,64,Fire);
        text(TEXT("MINI RALLY"),X+17,Upper+10,Ink,1.13f);
        text(FString::Printf(TEXT("%s   /   LAP %02d"),C->IsAIDriving()?TEXT("AI"):CarTires::Name(C->TireType),C->CompletedLaps+1),X+18,Upper+38,Muted,.79f);
        text(FString::Printf(TEXT("%d:%05.2f"),int(C->CurrentLapTime)/60,FMath::Fmod(C->CurrentLapTime,60.f)),X+153,Upper+17,Ink,1.32f);
        if(CornerRoad::Site(true) && !C->bWheelTelemetryOpen){
            box(X,Upper+96,274,51,Slate);
            text(CornerRoad::Readout(true,C->GetActorLocation()),X+14,Upper+102,Amber,.78f);
            text(FString::Printf(TEXT("%s  /  TC %s  /  ABS %s"),CarTires::BalanceName(C->DirtBalance),FCarDriverAids::Label(C->DriverAids.Traction),FCarDriverAids::Label(C->DriverAids.ABS)),X+14,Upper+125,Muted,.72f);
        }
        box(X,Upper+61,274*C->TrackProgress,3,Amber);
        if(C->CompletedLaps) {
            box(X,Upper+65,274,28,Slate);
            text(FString::Printf(TEXT("LAST  %.2f s      BEST  %.2f s"),C->LastLapTime,C->BestLapTime),X+17,Upper+71,Ink,.82f);
        }
        const auto& G=C->Ghost;
        button(TEXT("LapGhost"),G.Enabled?TEXT("GHOST ON   /   F4"):TEXT("GHOST OFF   /   F4"),Width-184,Upper,156,30,G.Enabled,.74f);
        if (G.Enabled) {
            box(Width-284,Upper+33,256,36,Slate);
            text(G.HasDelta ? FString::Printf(TEXT("%+.2f s    BEST   %.2f s"),G.Delta,G.Best.Duration()) :
                G.Armed ? TEXT("Recording clean lap") : G.InvalidReason.IsEmpty()?TEXT("Cross the timing line"):G.InvalidReason,
                Width-273,Upper+42,G.HasDelta && G.Delta<0 ? Mint : Ink,.83f);
        }
        // Stay with the first bend, even if a tighter bend follows it.
        auto Heading=[&](float M){
            return Route->GetDirectionAtDistanceAlongSpline(FMath::Fmod(Length*C->TrackProgress+M*100,Length),
                ESplineCoordinateSpace::Local).Rotation().Yaw;
        };
        float Turn=0,At=0;
        for(int M=14; M<=84; M+=5){
            const float Angle=FMath::FindDeltaAngleDegrees(Heading(M-14),Heading(M+14));
            if (Turn*Angle<0 || (Turn!=0 && FMath::Abs(Angle)<15)) break;
            if (FMath::Abs(Angle)>19 && FMath::Abs(Angle)>FMath::Abs(Turn)+2) { Turn=Angle; At=M; }
        }
        if (FMath::Abs(Turn)>19 && Movement->GetForwardSpeed()>100) {
            const float Center=Width*.5f;
            box(Center-93,Upper,186,48,Slate);
            const float Sign=Turn>0?1.f:-1.f;
            const auto Color=FMath::Abs(Turn)>42 ? Fire : Amber;
            for (float Side : {-1.f,1.f})
                DrawLine((Center-66-6*Sign)*Scale,(Upper+24+Side*11+MenuBarHeight)*Scale,
                    (Center-66+6*Sign)*Scale,(Upper+24+MenuBarHeight)*Scale,Color,5*Scale);
            text(FString::Printf(TEXT("%s    %.0f m"),Turn>0?TEXT("RIGHT"):TEXT("LEFT"),At+1),Center-42,Upper+13,Ink,1.03f);
        }
        }
        const int32 Gear=Movement->GetCurrentGear();
        const float Rev=FMath::Clamp(Movement->GetEngineRotationSpeed()/Movement->EngineSetup.MaxRPM,0.f,1.f);
        box(Dash,Top+23,256,105,Slate);
        box(Dash+12,Top+36,56,57,Rev>.93f ? Fire : FLinearColor(.09f,.14f,.18f));
        text(Gear<0?TEXT("R"):Gear==0?TEXT("N"):FString::FromInt(Gear),Dash+28,Top+38,Ink,2.4f);
        text(FString::Printf(TEXT("%03.0f"),Speed),Dash+81,Top+30,Ink,3.1f);
        text(TEXT("KM/H"),Dash+195,Top+61,Muted,.87f);
        for (int I=0;I<20;++I)
            box(Dash+12+11.7f*I,Top+106,10,8,I<Rev*20 ? (I>=17 ? Fire : Ink) : FLinearColor(.12f,.16f,.18f));
        if(Movement->GetHandbrakeInput()){
            box(Dash,Top-14,256,34,Fire);
            const bool Locked=Speed>8 && Movement->Wheels.Num()==4 &&
                FMath::Abs(Movement->Wheels[2]->GetWheelAngularVelocity())<.5f &&
                FMath::Abs(Movement->Wheels[3]->GetWheelAngularVelocity())<.5f;
            text(Locked?TEXT("REAR LOCK"):TEXT("HANDBRAKE"),Dash+76,Top-7,Ink,1.f);
        } else if(Speed<3 && !C->IsAIDriving()) {
            box(Dash,Top-14,256,34,Slate);
            text(TEXT("SPACE  /  A     HANDBRAKE"),Dash+19,Top-6,Amber,.88f);
        }
        if (C->bWheelTelemetryOpen) DrawWheelTelemetry(C,Scale,X,MenuBarHeight+Upper+(C->bDirtPad && C->bSurfaceSite?132:100),388);
        return;
    }
    box(22,22,322,102,Panel);box(22,22,4,102,Mint);
    text(TEXT("VEHICLE LAB  /  TEST FACILITY"),40,37,Mint,.9);
    text(C->IsSkidpadExperimentActive()?(C->SkidpadDirection()>0?TEXT("SKIDPAD / RIGHT TURN"):TEXT("SKIDPAD / LEFT TURN")):C->IsBumpExperimentActive()?(C->IsSmoothBumpExperiment()?TEXT("SMOOTH ROAD EXPERIMENT"):TEXT("SHARP BUMP EXPERIMENT")):C->bBenchRunning?TEXT("STANDARD EXPERIMENT"):C->CircuitDriver==ECarCircuitDriver::Limit?TEXT("LIMIT AI"):C->IsAIDriving()?TEXT("AI TEST DRIVER"):TEXT("HUMAN DRIVER"),40,67,Ink,1.25);
    text(C->bOnCircuit ? FString::Printf(TEXT("CIRCUIT  /  1.0 km  /  %s"),C->SelectedCarName()) : TEXT("DYNAMICS PAD"),40,101,Muted,.8);
    const float Speed=FMath::Abs(C->Movement()->GetForwardSpeed())*.036f;
    box(22,139,322,151,Panel);text(FString::Printf(TEXT("%03.0f"),Speed),40,149,Ink,3.f);
    text(TEXT("km/h"),203,180,Muted,1.f);
    const auto* Movement=C->Movement();
    const int32 Gear=Movement->GetCurrentGear();
    const float Rpm=Movement->GetEngineRotationSpeed();
    const bool ShiftLight=!Movement->GetUseAutoGears() && Gear>0 && Gear<Movement->TransmissionSetup.ForwardGearRatios.Num()
        && Rpm>=Movement->TransmissionSetup.ChangeUpRPM;
    const FString GearText=Gear<0?TEXT("R"):Gear==0?TEXT("N"):FString::FromInt(Gear);
    text(FString::Printf(TEXT("%s %s   /   %.0f RPM%s"),Movement->GetUseAutoGears()?TEXT("AUTO"):TEXT("MAN"),
        *GearText,Rpm,ShiftLight?TEXT("   SHIFT UP"):TEXT("")),40,218,ShiftLight?Amber:Ink,.88f);
    box(40,245,282,4,Muted);
    box(40,245,282*FMath::Clamp(Rpm/Movement->EngineSetup.MaxRPM,0.f,1.f),4,ShiftLight?Amber:Mint);
    const float Slip=FMath::Max(C->AxleScrub.X,C->AxleScrub.Y);
    if (Slip>.13f && !C->IsAIDriving() && !C->bBenchRunning) {
        const bool Front=C->AxleScrub.X>=.8f*Slip, Rear=C->AxleScrub.Y>=.8f*Slip;
        text(Front&&Rear?TEXT("BOTH AXLES SLIPPING"):Rear?TEXT("REAR TIRES SLIPPING"):TEXT("FRONT TIRES SLIPPING"),40,261,Amber,.75f);
        box(239,267,83,5,Muted);box(239,267,83*Slip,5,Amber);
    } else {
        text(FString::Printf(TEXT("THR %.0f%%    BRK %.0f%%    STR %+.0f%%"),C->Throttle*100,C->Brake*100,C->Steering*100),40,261,Mint,.75);
    }
    if(C->bWheelTelemetryOpen)DrawWheelTelemetry(C,Scale,22,MenuBarHeight+305,388);
    if(C->bBenchRunning){
        const float X=Width-412;box(X,22,390,165,Panel);
        text(C->IsSkidpadExperimentActive()?TEXT("CURRENT SETUP / 25 m SKIDPAD"):C->IsBumpExperimentActive()?(C->IsSmoothBumpExperiment()?TEXT("CURRENT SETUP  /  SMOOTH ROAD V1"):TEXT("CURRENT SETUP  /  SHARP BUMPS V1")):TEXT("CURRENT SETUP  /  STRAIGHT BENCH V1"),X+18,40,Mint,.85f);
        text(C->BenchStatus,X+18,78,Ink,.75f);
        text(TEXT("120 Hz step / playback speed can vary."),X+18,111,Mint,.7f);
        text(TEXT("TAB cancels and returns to the garage."),X+18,145,Muted,.75f);
    }else if(C->bOnCircuit){
        float X=Width-312;box(X,22,290,C->Ghost.Enabled?319:224,Panel);
        text(FString::Printf(TEXT("LAPS COMPLETED  %d"),C->CompletedLaps),X+18,38,Mint,.9f);
        text(FString::Printf(TEXT("Current       %.1f s"),C->CurrentLapTime),X+18,72,Ink,.9f);
        text(C->CompletedLaps>0?FString::Printf(TEXT("Session last / best   %.1f / %.1f s"),C->LastLapTime,C->BestLapTime):FString(TEXT("Session last / best    —")),X+18,103,Ink,.8f);
        if(C->IsAIDriving())text(FString::Printf(TEXT("Target %.0f km/h    Error %.2f m"),C->TargetSpeedKmh,C->CrossTrackErrorM),X+18,139,Muted,.75f);
        if(C->CircuitDriver==ECarCircuitDriver::Limit)text(C->LimitDriver.StatusText(C->Brake),X+18,161,Mint,.72f);
        box(X+18,184,254,4,FLinearColor(.08,.14,.17,1));box(X+18,184,254*C->TrackProgress,4,Mint);
        const auto& G=C->Ghost;
        button(TEXT("LapGhost"),G.Enabled?TEXT("GHOST  ON    /    F4 or L3"):TEXT("GHOST  OFF    /    F4 or L3"),X+18,201,254,33,G.Enabled,.78f);
        if(G.Enabled){
            if(G.HasDelta){
                const bool Level=FMath::Abs(G.Delta)<.005f;
                text(FString::Printf(TEXT("%+.2f s   %s"),Level?0.f:G.Delta,Level?TEXT("LEVEL"):G.Delta<0?TEXT("AHEAD"):TEXT("BEHIND")),X+18,242,Level?Ink:G.Delta<0?Mint:Amber,1.49f);
                if(G.HasChange)text(FMath::Abs(G.Change50)<.005f?FString(TEXT("Last 50 m    even")):FString::Printf(TEXT("Last 50 m    %s %.2f s"),G.Change50<0?TEXT("gained"):TEXT("lost"),FMath::Abs(G.Change50)),X+18,280,Ink,.84f);
            }else{
                text(G.Armed?TEXT("Recording first clean lap"):G.InvalidReason.IsEmpty()?TEXT("Cross the line to start"):G.InvalidReason,X+18,247,Ink,.87f);
                if(!G.Armed)text(TEXT("Timing resumes at the start line"),X+18,278,Muted,.75f);
            }
            if(G.Best.IsSet())text(FString::Printf(TEXT("Best  %.3f s%s"),G.Best.Duration(),G.SaveFailed?TEXT("   /   session only"):TEXT("")),X+18,308,Muted,.82f);
        }
    }
    const bool MoveHelp=C->bWheelTelemetryOpen && Height-141<305+367+12;
    const float HelpX=MoveHelp?Width-442:22;
    const float HelpBottom=Height;
    box(HelpX,HelpBottom-141,420,119,Panel);
    text(TEXT("RS back + / fwd -   [ ] shift   D-pad Down or \\ auto"),HelpX+18,HelpBottom-129,Ink,.75);
    text(TEXT("W/RT gas   S/LT brake   A/D or LS steer   R3/1 cockpit"),HelpX+18,HelpBottom-106,Ink,.70);
    text(TEXT("Press S/LT at rest to back up in AUTO   A/Space handbrake"),HelpX+18,HelpBottom-82,Ink,.70);
    text(TEXT("Y/C camera   X/R reset   B/Q reverse   Menu/Tab garage"),HelpX+18,HelpBottom-59,Mint,.70);
    text(TEXT("I AI/human   P pad   Enter circuit   B (key) bounce"),HelpX+18,HelpBottom-36,Muted,.73);
}
