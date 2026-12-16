#include "CarLab.h"
#include "CornerRoad.h"
#include "CarVenues.h"
#include "CarPresets.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerState.h"
#include "CarMovement.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#if PLATFORM_WINDOWS
#include "Windows/WinWheel.h"
#endif

namespace
{
    constexpr int32 TracksPerPage=6;

    int32 CurrentRouteIndex(const ACarPawn& Car)
    {
        const auto& Registry=FCarVenueRegistry::Get();
        if (Car.HillCourse) return Registry.IndexOf(Car.HillRouteKey);
        using Source=ECarRouteSource;
        const auto Active=Car.bDirtPad ? (Car.OnSnow()?Source::Winter:Source::Summer) :
            Car.OnRally() ? Source::Rally : Car.bOnCircuit || Car.bSetupOpen ? Source::Circuit : Source::Lab;
        return Registry.IndexOf(Registry.Base(Active).Key);
    }

    const FName Pages[]={TEXT("QuickTracks"),TEXT("QuickControls"),TEXT("QuickSetups"),TEXT("QuickPresets"),TEXT("QuickHelp")};
    struct FSetupTopic
    {
        const TCHAR* Label;
        const TCHAR* Title;
        struct { const TCHAR* Step; const TCHAR* Detail; } Steps[3];
    };
    constexpr FSetupTopic Topics[]={
        {TEXT("Start here"),TEXT("Find a starting setup"),{
            {TEXT("Choose a preset for your surface"),TEXT("Try Gravel Rally on dirt or Snow & Ice on the winter pad.")},
            {TEXT("Drive one familiar corner"),TEXT("Repeat the same line at the same speed. Notice when grip fades.")},
            {TEXT("Change one setting at a time"),TEXT("Save the original in one slot and the new version in another.")}
        }},
        {TEXT("Runs wide"),TEXT("The front tires slide wide"),{
            {TEXT("On the way in"),TEXT("Brake a little earlier. Ease off the pedal as you turn in.")},
            {TEXT("In the middle of a dirt turn"),TEXT("Fit Dirt tires. Move Dirt balance from Stable to Sport, then test.")},
            {TEXT("When you accelerate"),TEXT("Roll on the throttle as you unwind the steering. Try more TC if tires spin.")}
        }},
        {TEXT("Rear slides"),TEXT("The rear steps out too far"),{
            {TEXT("On dirt or snow"),TEXT("Set Dirt balance to Stable. Try the Snow & Ice preset on the winter pad.")},
            {TEXT("When braking"),TEXT("Move brake bias one point forward. Release the handbrake sooner.")},
            {TEXT("Under power"),TEXT("Raise traction control one level and repeat the same corner.")}
        }},
        {TEXT("Braking"),TEXT("Balance the foot brake"),{
            {TEXT("Start with Auto or a preset"),TEXT("The percentage is the front share. Click the bias value to restore Auto.")},
            {TEXT("If one end locks first"),TEXT("Shift one point away from that end. Test again in a straight line.")},
            {TEXT("Handbrake feel"),TEXT("The lever acts on the rear only. Adjust its strength under Controls.")}
        }},
        {TEXT("Bumps & jumps"),TEXT("Keep the tires on the ground"),{
            {TEXT("Hard hit on landing"),TEXT("Try Rallycross or add bump travel if the suspension bottoms out.")},
            {TEXT("Tires lose contact over a crest"),TEXT("Add droop travel so the wheels can reach down into dips.")},
            {TEXT("Bouncing after a bump"),TEXT("Raise damping one step at the end that keeps bouncing. Retest.")}
        }},
        {TEXT("Saving setups"),TEXT("Keep a setup you like"),{
            {TEXT("Select a slot in Setups"),TEXT("Save with K or X. To replace an occupied slot, confirm with Save again.")},
            {TEXT("Give it a name"),TEXT("Choose Rename and type a name. Load with L or A to drive it again.")},
            {TEXT("Use at startup"),TEXT("Choose a saved slot for launch. Clear Startup restores the usual start.")}
        }}
    };
    constexpr int32 TopicCount=UE_ARRAY_COUNT(Topics);
}

bool ACarPawn::SelectQuickPage(EQuickPage Page)
{
    if (RenamePanel || Tour.Active || Study.Active() || SpringComparison.Active || !GetWorld()) return false;
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Panel) return false;
#endif
    auto* PC=Cast<APlayerController>(GetController());
    if (!PC || Page==EQuickPage::Closed) return false;
    if (QuickPage!=EQuickPage::Closed) {
        if(QuickOwner.Get()!=PC)return false;
        bConfirmSave=false;
        QuickPage=Page;
        return true;
    }
    if (GetWorld()->IsPaused() || !PC->SetPause(true)) return false;
    QuickOwner=PC;
    bControllerMenuOpen=bConfirmSave=false;
    TrackChoice=FMath::Max(0,CurrentRouteIndex(*this));
    QuickPage=Page;
    if (!QuickInput) {
        QuickInput=NewObject<UInputComponent>(this);
        QuickInput->RegisterComponent();
        QuickInput->bBlockInput=true;
        QuickInput->Priority=100;
        for (const FKey& Key : {EKeys::Escape,EKeys::Tab,EKeys::Slash,EKeys::F2,EKeys::Up,EKeys::Down,
            EKeys::Left,EKeys::Right,EKeys::Enter,EKeys::Gamepad_DPad_Up,EKeys::Gamepad_DPad_Down,
            EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Right,EKeys::Gamepad_FaceButton_Bottom,
            EKeys::Gamepad_FaceButton_Right,EKeys::Gamepad_LeftShoulder,EKeys::Gamepad_RightShoulder,
            EKeys::Gamepad_Special_Right,EKeys::Insert,EKeys::PageDown,EKeys::K,EKeys::L,EKeys::N,EKeys::S,EKeys::W,EKeys::C,
            EKeys::Gamepad_FaceButton_Left,EKeys::Gamepad_FaceButton_Top})
            QuickInput->BindKey(Key,IE_Pressed,this,&ACarPawn::QuickKey).bExecuteWhenPaused=true;
    }
    PC->PushInputComponent(QuickInput);
    EnableMenuInput();
#if PLATFORM_WINDOWS
    // Stop motor output as soon as gameplay pauses, including between HUD draws.
    if (WinWheel && !bTestMode) WinWheel->Tick(*this,false);
#endif
    return true;
}

void ACarPawn::OpenTracks() { SelectQuickPage(EQuickPage::Tracks); }
void ACarPawn::OpenControls() { SelectQuickPage(EQuickPage::Controls); }
void ACarPawn::OpenPresets() { SelectQuickPage(EQuickPage::Presets); }

void ACarPawn::OpenSetups()
{
    if (!SelectQuickPage(EQuickPage::Setups))return;
    SlotMessage.Reset();
    RefreshSlots();
}

void ACarPawn::CloseQuickMenu()
{
    EndRenameSetup();
    if (QuickPage==EQuickPage::Closed) return;
    bConfirmSave=false;
    QuickPage=EQuickPage::Closed;
    auto* PC=QuickOwner.Get();
    QuickOwner.Reset();
    bControllerHandbrakeHeld=bWheelHandbrakeHeld=false;
    if (PC) {
        if(QuickInput)PC->PopInputComponent(QuickInput);
        auto* World=GetWorld();
        if(!World || World->bIsTearingDown)return;
        if(World->IsPaused() && World->GetWorldSettings()->GetPauserPlayerState()==PC->GetPlayerState<APlayerState>())
            PC->SetPause(false);
        // Re-read Space. Controller A can also confirm a menu choice and
        // the wheel was released on pause. Both require a fresh press.
        if (PC==GetController() && !IsActorBeingDestroyed() && IsHumanDriving()) {
            Movement()->SetHandbrakeInput(PC->IsInputKeyDown(EKeys::SpaceBar));
            AcceleratorPedal=BrakePedal=0;
            SetControls(0,0,0);
        }
    }
}

void ACarPawn::QuickKey(FKey Key)
{
    if(RenamePanel){
        if(Key==EKeys::Escape || Key==EKeys::Gamepad_FaceButton_Right)EndRenameSetup();
        return;
    }
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Panel) {
        WinWheel->Navigate(*this,Key);
        return;
    }
#endif
    const bool Down=Key==EKeys::Down || Key==EKeys::Gamepad_DPad_Down;
    const bool Up=Key==EKeys::Up || Key==EKeys::Gamepad_DPad_Up;
    const bool Left=Key==EKeys::Left || Key==EKeys::Gamepad_DPad_Left;
    const bool Right=Key==EKeys::Right || Key==EKeys::Gamepad_DPad_Right;
    if (Key==EKeys::Escape || Key==EKeys::Gamepad_FaceButton_Right || Key==EKeys::Gamepad_Special_Right)
        QuickAction(TEXT("QuickBack"));
    else if (Key==EKeys::F2) QuickAction(TEXT("QuickWheel"));
    else if (Key==EKeys::Insert) QuickAction(TEXT("QuickSetups"));
    else if (Key==EKeys::PageDown) QuickAction(TEXT("QuickReview"));
    else if (Key==EKeys::Slash) QuickAction(TEXT("QuickControls"));
    else if (Key==EKeys::Tab || Key==EKeys::Gamepad_LeftShoulder || Key==EKeys::Gamepad_RightShoulder) {
        const int Current=int32(QuickPage)-1;
        constexpr int Count=UE_ARRAY_COUNT(Pages);
        QuickAction(Pages[(Current+(Key==EKeys::Gamepad_LeftShoulder?Count-1:1))%Count]);
    }
    else if(QuickPage==EQuickPage::Help) {
        if(Up || Down || Left || Right)HelpTopic=(HelpTopic+TopicCount+(Up || Left ? -1 : 1))%TopicCount;
        else if(Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom)
            QuickAction(HelpTopic==TopicCount-1 ? TEXT("QuickSetups") : TEXT("QuickPresets"));
    }
    else if(QuickPage==EQuickPage::Presets) {
        if(Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom)QuickAction(TEXT("QuickApply"));
        else if(Up || Down || Left || Right)
            PresetChoice=(PresetChoice+CarPresets::Count+(Up?-2:Down?2:Left?-1:1))%CarPresets::Count;
    }
    else if (QuickPage==EQuickPage::Setups) {
        if (Key==EKeys::C) QuickAction(TEXT("QuickCar"));
        else if (Key==EKeys::K || Key==EKeys::Gamepad_FaceButton_Left) QuickAction(TEXT("QuickSave"));
        else if (Key==EKeys::N) QuickAction(TEXT("QuickRename"));
        else if (Key==EKeys::S || Key==EKeys::Gamepad_FaceButton_Top) QuickAction(TEXT("QuickStartup"));
        else if (Key==EKeys::L || Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom) QuickAction(TEXT("QuickLoad"));
        else if(Up || Down || Left || Right)
            QuickAction(FName(*FString::Printf(TEXT("QuickSlot%d"),(SetupSlot+SlotCount+(Up?-2:Down?2:Left?-1:1))%SlotCount)));
    }
    else if (QuickPage==EQuickPage::Tracks && (Key==EKeys::W || Key==EKeys::Gamepad_FaceButton_Left))
        QuickAction(TEXT("QuickWear"));
    else if (Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom) {
#if PLATFORM_WINDOWS
        QuickAction(QuickPage==EQuickPage::Tracks ? TEXT("QuickDrive") : TEXT("QuickWheel"));
#else
        QuickAction(QuickPage==EQuickPage::Tracks ? TEXT("QuickDrive") : TEXT("QuickBack"));
#endif
    }
    else if (QuickPage==EQuickPage::Controls) {
        const bool Less=Key==EKeys::Left || Key==EKeys::Gamepad_DPad_Left;
        if (Less || Key==EKeys::Right || Key==EKeys::Gamepad_DPad_Right) {
            const int Level=CastChecked<UCarMovement>(Movement())->RallyBrakeLevel;
            QuickAction(FName(*FString::Printf(TEXT("QuickLever%d"),(Level+(Less ? 2 : 1))%3)));
        }
    }
    else if (QuickPage==EQuickPage::Tracks && (Up || Down || Left || Right)) {
        const int32 Count=FCarVenueRegistry::Get().Routes().Num();
        if (Count) TrackChoice=(TrackChoice+Count+(Up?-2:Down?2:Left?-1:1))%Count;
    }
}

void ACarPawn::QuickAction(FName Action)
{
    if (QuickPage==EQuickPage::Closed || RenamePanel) return;
#if PLATFORM_WINDOWS
    if (WinWheel && WinWheel->Panel) {
        if (Action==TEXT("QuickBack") || Action==TEXT("QuickWheel")) WinWheel->Close();
        return;
    }
    if (Action==TEXT("QuickWheel")) { OpenControls(); ToggleWheelPanel(); return; }
#endif
    if (Action!=TEXT("QuickSave")) bConfirmSave=false;
    if (Action==TEXT("QuickBack")) { CloseQuickMenu(); return; }
    if (Action==TEXT("QuickSetups")) { OpenSetups(); return; }
    if (Action==TEXT("QuickPresets")) { OpenPresets(); return; }
    if (Action==TEXT("QuickHelp")) { SelectQuickPage(EQuickPage::Help); return; }
    if (Action==TEXT("QuickTracks")) { OpenTracks(); return; }
    if (Action==TEXT("QuickControls")) { OpenControls(); return; }
    if (Action==TEXT("QuickReview")) { ReviewTelemetry(); return; }
    if (Action==TEXT("QuickGarage")) { CloseQuickMenu(); MenuAction(TEXT("MenuGarage")); return; }
    if (QuickPage==EQuickPage::Help) {
        for(int I=0;I<TopicCount;++I)
            if(Action==FName(*FString::Printf(TEXT("QuickTopic%d"),I))) { HelpTopic=I; return; }
        return;
    }
    if(QuickPage==EQuickPage::Presets) {
        for(int I=0;I<CarPresets::Count;++I)
            if(Action==FName(*FString::Printf(TEXT("QuickPreset%d"),I))) {PresetChoice=I;return;}
        if(Action==TEXT("QuickApply") && !bHistoryOpen && !bBenchRunning) {
            CloseQuickMenu();
            ApplyPreset(PresetChoice);
        }
        return;
    }
    if (QuickPage==EQuickPage::Setups) {
        for(int I=0;I<SlotCount;++I)
            if(Action==FName(*FString::Printf(TEXT("QuickSlot%d"),I))) { SetupSlot=I; SlotMessage.Reset(); return; }
        if(bHistoryOpen || bBenchRunning) return;
        if(Action==TEXT("QuickCar") && bSetupOpen) { CycleCar(); SlotMessage=GarageMessage; }
        if(Action==TEXT("QuickSave")) SaveSetup();
        if(Action==TEXT("QuickLoad")) LoadSetup();
        if(Action==TEXT("QuickRename")) BeginRenameSetup();
        if(Action==TEXT("QuickStartup")) ToggleStartupSetup();
        if(Action==TEXT("QuickFolder")) ShowSetupFolder();
        return;
    }
    if (QuickPage==EQuickPage::Controls) {
        if(Action==TEXT("QuickLogs")){ShowTelemetryFolder();return;}
        if(Action==TEXT("QuickRate")){bLogEveryFrame=!bLogEveryFrame;return;}
        for (int I=0;I<3;++I) {
            if (Action!=FName(*FString::Printf(TEXT("QuickLever%d"),I))) continue;
            auto* Drive=CastChecked<UCarMovement>(Movement());
            if(Drive->RallyBrakeLevel!=I){
                Drive->SetRallyBrakeLevel(I);
                RecordControlChange();
            }
            if (!bTestMode) {
                GConfig->SetInt(TEXT("VehicleLab.Rally"),TEXT("Handbrake"),I,GGameUserSettingsIni);
                GConfig->Flush(false,GGameUserSettingsIni);
            }
            return;
        }
        return;
    }
    const auto& Routes=FCarVenueRegistry::Get().Routes();
    if (!Routes.IsValidIndex(TrackChoice)) return;
    if(Action==TEXT("QuickWear") && Routes[TrackChoice].Source==ECarRouteSource::Rally){
        SetRoadWear(!bRoadWear);
        return;
    }
    if (Action==TEXT("QuickNext")) {
        TrackChoice=(TrackChoice/TracksPerPage+1)*TracksPerPage;
        if (TrackChoice>=Routes.Num()) TrackChoice=0;
        return;
    }
    for(int32 I=0; I<Routes.Num(); ++I)
        if(Action==FName(*FString::Printf(TEXT("QuickVenue%d"),I))) { TrackChoice=I; return; }
    if (Action==TEXT("QuickSurface")) {
        CloseQuickMenu();
        SurfaceLane=0;
        StartDirtPad(false,true);
        return;
    }
    if(Action==TEXT("QuickStable")){
        const auto& Selected=Routes[TrackChoice];
        if(Selected.Source!=ECarRouteSource::Rally && Selected.Source!=ECarRouteSource::RallyStage)return;
        CloseQuickMenu();
        TireType=ECarTire::Dirt;
        DirtBalance=EDirtBalance::Stable;
        DriverAids.Traction=ECarAssist::High;
        DriverAids.ABS=ECarAssist::High;
        if(Selected.Source==ECarRouteSource::Rally)StartCircuit(true);
        else DriveHillRoute(Selected);
        return;
    }
    if (Action==TEXT("QuickDrive")) {
        CloseQuickMenu();
        const auto& Route=Routes[TrackChoice];
        switch (Route.Source) {
        case ECarRouteSource::Circuit: MenuAction(TEXT("MenuCircuit")); break;
        case ECarRouteSource::Rally: MenuAction(TEXT("MenuRally")); break;
        case ECarRouteSource::Lab: MenuAction(TEXT("MenuPad")); break;
        case ECarRouteSource::Summer: MenuAction(TEXT("MenuDirt")); break;
        case ECarRouteSource::Winter: MenuAction(TEXT("MenuWinter")); break;
        case ECarRouteSource::RallyStage:
        case ECarRouteSource::Hill:
            if (!HillCourse || HillRouteKey!=Route.Key) DriveHillRoute(Route);
            break;
        }
    }
}

void ACarLabHUD::DrawQuickMenu(ACarPawn& Car)
{
    const bool Tracks=Car.QuickPage==ACarPawn::EQuickPage::Tracks;
    const float S=FMath::Min(Canvas->SizeX/1100.f,Canvas->SizeY/706.f);
    const float X=(Canvas->SizeX-1000*S)*.5f,Y=(Canvas->SizeY-640*S)*.5f;
    const FLinearColor Ink(.925f,.962f,.96f),Muted(.53f,.65f,.70f),Mint(.19f,.90f,.69f);
    const FLinearColor Base(.013f,.027f,.039f),Tile(.038f,.067f,.088f),Selected(.038f,.17f,.165f);
    const FLinearColor Gold(1.f,.61f,.22f);
    auto Rect=[&](float L,float T,float W,float H,FLinearColor Color){
        DrawRect(Color,X+L*S,Y+T*S,W*S,H*S);
    };
    auto Text=[&](const FString& Label,float L,float T,float Size,FLinearColor Color){
        DrawText(Label,Color,X+L*S,Y+T*S,GEngine->GetMediumFont(),Size*S);
    };
    auto Hit=[&](FName Name,float L,float T,float W,float H){
        AddHitBox(FVector2D(X+L*S,Y+T*S),FVector2D(W*S,H*S),Name,true);
    };
    auto Button=[&](FName Name,const FString& Label,float L,float T,float W,bool Primary){
        Rect(L,T,W,49,Primary ? Mint : Tile);
        Text(Label,L+20,T+14,1.f,Primary ? Base : Ink);
        Hit(Name,L,T,W,49);
    };
    DrawRect(FLinearColor(.002f,.006f,.01f,.77f),0,0,Canvas->SizeX,Canvas->SizeY);
    Rect(0,0,1000,640,Base);
    Rect(0,0,1000,3,Mint);
    Text(Car.bSetupOpen ? TEXT("VEHICLE LAB    /    GARAGE") : TEXT("VEHICLE LAB    /    PAUSED"),35,26,.86f,Muted);
    const bool Setups=Car.QuickPage==ACarPawn::EQuickPage::Setups;
    const bool Presets=Car.QuickPage==ACarPawn::EQuickPage::Presets;
    const bool Help=Car.QuickPage==ACarPawn::EQuickPage::Help;
    const TCHAR* Titles[]={TEXT("Tracks"),TEXT("Controls"),TEXT("Setups"),TEXT("Presets"),TEXT("Help")};
    static_assert(UE_ARRAY_COUNT(Titles)==UE_ARRAY_COUNT(Pages));
    for (int I=0; I<UE_ARRAY_COUNT(Pages); ++I) {
        const float L=35+I*156;
        const bool Active=int32(Car.QuickPage)==I+1;
        Text(Titles[I],L,61,1.56f,Active ? Ink : Muted);
        const float W=I==4 ? 88.f : 146.f;
        if (Active) Rect(L,110,W-12,4,Mint);
        Hit(Pages[I],L,54,W,62);
    }
    Button(TEXT("QuickBack"),Car.bSetupOpen ? TEXT("BACK    ESC / B") : TEXT("RESUME    ESC / B"),763,42,202,false);
    Rect(35,116,930,1,Tile);
    if (Tracks) {
        const auto& Routes=FCarVenueRegistry::Get().Routes();
        const int32 First=Car.TrackChoice/TracksPerPage*TracksPerPage;
        if (Routes.Num()>TracksPerPage)
            Button(TEXT("QuickNext"),FString::Printf(TEXT("NEXT    %d / %d"),First/TracksPerPage+1,
                FMath::DivideAndRoundUp(Routes.Num(),TracksPerPage)),497,489,190,false);
        for (int I=First; I<FMath::Min(First+TracksPerPage,Routes.Num()); ++I) {
            const auto& V=Routes[I];
            const auto Source=V.Source;
            const bool Winter=Source==ECarRouteSource::Winter;
            const bool Chosen=Car.TrackChoice==I;
            const float L=35+(I%2)*473,T=134+((I-First)/2)*115;
            const float W=457;
            Rect(L,T,W,104,Chosen ? Selected : Tile);
            if (Chosen) Rect(L,T,5,104,Mint);
            Text(V.Summary,L+21,T+11,.84f,V.SuggestDirt() ? Gold : Mint);
            Text(V.Name,L+21,T+35,1.45f,Ink);
            Text(V.Description,L+21,T+74,.9f,Muted);
            // Small schematic icons, independent of which course is loaded.
            auto Line=[&](float A,float B,float C,float D,FLinearColor Color){
                DrawLine(X+(L+335+A)*S,Y+(T+4+B)*S,X+(L+335+C)*S,Y+(T+4+D)*S,Color,3.f*S);
            };
            auto Route=[&](std::initializer_list<FVector2D> Points){
                auto A=*Points.begin();
                for(const auto& B:Points) {
                    if (A!=B) Line(A.X,A.Y,B.X,B.Y,Chosen ? Mint : Muted);
                    A=B;
                }
                Rect(L+331+Points.begin()->X,T+Points.begin()->Y,8,8,Gold);
            };
            if (Source==ECarRouteSource::Circuit) Route({{22,73},{8,59},{8,38},{20,25},{77,25},{92,39},{92,57},{77,73},{22,73}});
            if (Source==ECarRouteSource::Rally) Route({{21,21},{55,21},{93,39},{84,57},{57,41},{44,52},{58,73},{43,84},{8,66},{21,48},{6,34},{21,21}});
            if (Source==ECarRouteSource::RallyStage) Route({{10,18},{28,20},{35,33},{33,45},{48,58},{75,57},{88,79}});
            if (Source==ECarRouteSource::Hill) Route({{12,85},{37,65},{23,59},{29,52},{76,50},{81,41},{45,34},{53,24},{84,11}});
            if (Source==ECarRouteSource::Lab) {
                for (int K=0;K<24;++K) {
                    const float A=K*PI/12,B=(K+1)*PI/12;
                    Line(45+28*FMath::Cos(A),41+28*FMath::Sin(A),45+28*FMath::Cos(B),41+28*FMath::Sin(B),Chosen?Mint:Muted);
                }
                Line(6,80,92,80,Gold);
            }
            if (Source==ECarRouteSource::Summer || Winter) {
                for (int J:{0,1}) for (int K=0;K<24;++K) {
                    const float A=K*PI/12,B=(K+1)*PI/12,C=27+J*46;
                    Line(C+23*FMath::Cos(A),48+23*FMath::Sin(A),C+23*FMath::Cos(B),48+23*FMath::Sin(B),J?(Winter?FLinearColor(.34f,.74f,1.f):Gold):Mint);
                }
            }
            Hit(FName(*FString::Printf(TEXT("QuickVenue%d"),I)),L,T,W,104);
        }
        if (!Routes.IsValidIndex(Car.TrackChoice)) {
            Text(TEXT("Tracks unavailable. Check Data/venues.json."),35,145,1.f,Gold);
        } else {
            const auto& SelectedRoute=Routes[Car.TrackChoice];
            if(SelectedRoute.Source==ECarRouteSource::Summer){
                Button(TEXT("QuickSurface"),TEXT("SURFACE LAB    6"),35,489,240,false);
                Text(TEXT("13 test lanes"),287,490,.92f,Ink);
                Text(FString::Printf(TEXT("Tires    %s"),CarTires::Name(Car.TireType)),287,516,.85f,Muted);
            }else if(SelectedRoute.Source==ECarRouteSource::Rally){
                Button(TEXT("QuickWear"),Car.bRoadWear ? TEXT("ROAD WEAR   ON    W / X") : TEXT("ROAD WEAR   OFF   W / X"),35,489,240,Car.bRoadWear);

                Button(TEXT("QuickStable"),TEXT("DRIVE STABLE"),287,489,199,false);
            }else if(SelectedRoute.Source==ECarRouteSource::RallyStage){
                Text(TEXT("Dirt tires   /   High assists"),35,490,.81f,Mint);
                Text(TEXT("Stable balance"),35,516,.81f,Muted);
                Button(TEXT("QuickStable"),TEXT("DRIVE STABLE"),287,489,199,false);
            }else{
                Text(FString::Printf(TEXT("Fitted tires    %s"),CarTires::Name(Car.TireType)),35,487,1.02f,Ink);
                Text(SelectedRoute.Source==ECarRouteSource::Winter ? TEXT("Try the Snow & Ice preset. Press 5 on the pad for the jump.") :
                    SelectedRoute.SuggestDirt() && Car.TireType!=ECarTire::Dirt ? TEXT("Dirt tires recommended. Change tires in the garage.") :
                    TEXT("Your garage setup carries over to the selected track."),35,517,.88f,Muted);
            }
            Button(TEXT("QuickDrive"),TEXT("DRIVE    ENTER / A"),709,489,256,true);
        }
    } else if(Presets) {
        Text(TEXT("Choose a starting setup for the current car. Your saved slots stay unchanged."),35,134,.98f,Ink);
        for(int I=0;I<CarPresets::Count;++I) {
            const float L=35+(I%2)*473,T=171+(I/2)*103;
            const auto& P=CarPresets::List[I];
            const bool Chosen=Car.PresetChoice==I;
            Rect(L,T,457,93,Chosen?Selected:Tile);
            if(Chosen)Rect(L,T,5,93,Mint);
            Text(P.Name,L+19,T+9,1.18f,Ink);
            Text(P.Description,L+19,T+39,.84f,Muted);
            Text(FString::Printf(TEXT("%s tires    /    %.0f%% front brake    /    %.0f cm bump"),CarTires::Name(P.Tires),P.FrontBias,P.Bump),
                L+19,T+65,.82f,Chosen?Mint:Gold);
            Hit(FName(*FString::Printf(TEXT("QuickPreset%d"),I)),L,T,457,93);
        }
        if(Car.bHistoryOpen || Car.bBenchRunning)Text(TEXT("Return to the garage to apply a preset."),35,503,1.f,Gold);
        else {
            Text(Car.bSetupOpen?TEXT("Applying replaces your unsaved adjustments."):TEXT("Applying replaces unsaved settings and restarts this run."),35,503,.93f,Gold);
            Button(TEXT("QuickApply"),TEXT("APPLY    ENTER / A"),709,489,256,true);
        }
    } else if(Help) {
        for(int I=0;I<TopicCount;++I) {
            const float T=135+I*69;
            const bool Active=I==Car.HelpTopic;
            Rect(35,T,217,60,Active?Selected:Tile);
            if(Active)Rect(35,T,5,60,Mint);
            Text(Topics[I].Label,55,T+18,1.02f,Active?Mint:Ink);
            Hit(FName(*FString::Printf(TEXT("QuickTopic%d"),I)),35,T,217,60);
        }
        const auto& Topic=Topics[Car.HelpTopic];
        Rect(270,135,695,405,Tile);
        Text(Topic.Title,296,157,1.42f,Ink);
        for(int I=0;I<UE_ARRAY_COUNT(Topic.Steps);++I) {
            Text(Topic.Steps[I].Step,296,218+I*83,1.08f,Mint);
            Text(Topic.Steps[I].Detail,296,248+I*83,.88f,Ink);
        }
        const bool Saving=Car.HelpTopic==TopicCount-1;
        Button(Saving?TEXT("QuickSetups"):TEXT("QuickPresets"),Saving?TEXT("SETUPS   ENTER / A"):TEXT("PRESETS   ENTER / A"),296,469,255,true);
    } else if(Setups) {
        Text(FString::Printf(TEXT("Current    /    %s    /    %s tires    /    %s dirt balance    /    %.0f kg"),
            Car.SelectedCarName(),CarTires::Name(Car.TireType),CarTires::BalanceName(Car.DirtBalance),Car.VehicleMassKg),
            35,134,.94f,Ink);
        if(Car.bSetupOpen && !Car.bHistoryOpen && !Car.bBenchRunning){
            Rect(748,122,217,40,Selected);
            Text(TEXT("NEXT CAR     /     C"),775,133,.94f,Mint);
            Hit(TEXT("QuickCar"),748,122,217,40);
        }
        for(int I=0;I<Car.SlotCount;++I) {
            const float L=35+(I%2)*473,T=171+(I/2)*103;
            const bool Chosen=Car.SetupSlot==I;
            Rect(L,T,457,93,Chosen?Selected:Tile);
            if(Chosen)Rect(L,T,5,93,Mint);
            const bool Startup=I==Car.StartupSlot;
            Text(FString::Printf(TEXT("%02d"),I+1),L+18,T+(Startup?15:27),1.62f,Chosen?Mint:Muted);
            if(Startup)Text(TEXT("START"),L+13,T+57,.86f,Gold);
            const bool Empty=Car.SlotSummary[I].IsEmpty();
            float TW=0,TH=0;
            GetTextSize(Car.SlotSummary[I],TW,TH,GEngine->GetMediumFont(),1.f);
            Text(Empty?TEXT("Empty slot"):Car.SlotSummary[I],L+76,T+18,FMath::Min(1.1f,363.f/FMath::Max(1.f,TW)),Empty?Muted:Ink);
            Text(Empty?TEXT("Save current setup here"):Car.SlotDetails[I],L+76,T+55,.91f,Muted);
            Hit(FName(*FString::Printf(TEXT("QuickSlot%d"),I)),L,T,457,93);
        }
        if(Car.bHistoryOpen || Car.bBenchRunning) Text(TEXT("Return to the garage to save or load a setup."),35,503,1.f,Gold);
        else {
            const FString Message=Car.SlotMessage.IsEmpty() ? (Car.bSetupOpen?TEXT("Select a slot to save or load."):TEXT("Loading restarts the current run.")) : Car.SlotMessage;
            float TW=0,TH=0;
            GetTextSize(Message,TW,TH,GEngine->GetMediumFont(),1.f);
            Text(Message,35,504,FMath::Min(1.f,480.f/FMath::Max(1.f,TW)),Car.bConfirmSave?Gold:Mint);
            Button(TEXT("QuickSave"),Car.bConfirmSave?TEXT("REPLACE   K / X"):TEXT("SAVE   K / X"),531,489,210,Car.bConfirmSave);
            Button(TEXT("QuickLoad"),TEXT("LOAD   L / A"),755,489,210,!Car.bConfirmSave);
        }
    } else {
        const TCHAR* Rows[][3]={
            {TEXT("Accelerate / brake"),TEXT("W  /  S"),TEXT("RT  /  LT")},
            {TEXT("Steer"),TEXT("A  /  D"),TEXT("Left stick")},
            {TEXT("Handbrake    hold"),TEXT("Space"),TEXT("A")},
            {TEXT("Shift up / down"),TEXT("]  /  ["),TEXT("Right stick back / forward")},
            {TEXT("Auto / manual on hill climb"),TEXT("Backslash"),TEXT("D-pad down")},
            {TEXT("Reverse"),TEXT("Q"),TEXT("B")},
            {TEXT("Camera / cockpit"),TEXT("C  /  1"),TEXT("Y  /  Right stick click")},
            {TEXT("Rejoin / restart"),TEXT("F3  /  R"),TEXT("D-pad up  /  X")},
            {TEXT("Garage"),TEXT("Tab"),TEXT("Menu")}
        };
        Text(TEXT("DRIVING"),51,137,.81f,Mint);
        Text(TEXT("KEYBOARD"),394,137,.81f,Mint);
        Text(TEXT("GAMEPAD"),630,137,.81f,Mint);
        for (int32 I=0;I<UE_ARRAY_COUNT(Rows);++I) {
            const float T=160+28*I;
            if (I%2==0) Rect(35,T,930,28,Tile);
            Text(Rows[I][0],51,T+4,.92f,I==2 ? Gold : Ink);
            Text(Rows[I][1],394,T+4,.92f,Ink);
            Text(Rows[I][2],630,T+4,.92f,Ink);
        }
        Text(TEXT("Rally and Dirt Pad handbrake"),35,425,1.04f,Ink);
        Text(TEXT("Left / right to adjust"),35,449,.78f,Muted);
        const TCHAR* Levels[]={TEXT("Gentle"),TEXT("Normal"),TEXT("Firm")};
        const int Level=CastChecked<UCarMovement>(Car.Movement())->RallyBrakeLevel;
        for (int I=0;I<3;++I) {
            Button(FName(*FString::Printf(TEXT("QuickLever%d"),I)),Levels[I],394+I*193,423,185,I==Level);
        }
#if PLATFORM_WINDOWS
        Text(TEXT("Wheel calibration and button bindings"),35,486,1.02f,Ink);
        Text(TEXT("Bind a spare button for the handbrake. Save & Enable keeps the profile."),35,516,.85f,Muted);
        Button(TEXT("QuickWheel"),TEXT("WHEEL & PEDALS    F2"),709,489,256,true);
#else
        Text(TEXT("For a tighter turn, pull the handbrake briefly and unwind the steering as you release."),35,500,1.f,Ink);
#endif
    }
    Rect(35,563,930,1,Tile);
    if(Car.QuickPage==ACarPawn::EQuickPage::Controls) {
        Text(Car.bLogDataLost?TEXT("Log incomplete"):Car.bLogWriteFailed?TEXT("Log retrying"):TEXT("DATA LOGGER"),
            35,581,.88f,(Car.bLogWriteFailed || Car.bLogDataLost)?Gold:Mint);
        Text(Car.LogMessage.IsEmpty()?TEXT("PgUp   Mark event"):Car.LogMessage,35,604,.76f,Muted);
        Button(TEXT("QuickRate"),Car.bLogEveryFrame?TEXT("PRO   120 Hz"):TEXT("20 Hz   /   PRO"),235,578,162,Car.bLogEveryFrame);
        Button(TEXT("QuickLogs"),TEXT("LOG FOLDER"),408,578,156,false);
        Button(TEXT("QuickReview"),TEXT("TELEMETRY    PgDn"),575,578,224,true);
    } else if(Setups && !Car.bHistoryOpen && !Car.bBenchRunning) {
        Button(TEXT("QuickRename"),TEXT("RENAME   N"),35,578,170,false);
        Button(TEXT("QuickStartup"),Car.SetupSlot==Car.StartupSlot?TEXT("CLEAR STARTUP   S / Y"):TEXT("USE AT STARTUP   S / Y"),217,578,270,false);
        Button(TEXT("QuickFolder"),TEXT("OPEN FOLDER"),499,578,205,false);
    } else Text(Help ? TEXT("Arrows / D-pad    Select topic         Tab / LB / RB    Switch page") :
        Presets ? TEXT("Arrows / D-pad    Select preset         Tab / LB / RB    Switch page") :
        Setups ? TEXT("Arrows / D-pad    Select slot         Tab / LB / RB    Switch page") :
        Tracks ? TEXT("Arrows / D-pad    Select track         Tab / LB / RB    Switch page") :
        TEXT("Tab / LB / RB    Switch page         Esc / B    Back"),35,588,.92f,Muted);
    if(Tracks)Button(TEXT("QuickReview"),TEXT("TELEMETRY    PgDn"),575,578,224,true);
    Button(TEXT("QuickGarage"),TEXT("GARAGE"),819,578,146,false);
}
