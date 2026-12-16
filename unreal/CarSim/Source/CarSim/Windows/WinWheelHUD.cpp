#include "WinWheel.h"
#include "WinWheelDevices.h"
#include "../CarLab.h"
#include "Engine/Engine.h"

bool FWinWheel::Draw(ACarLabHUD& HUD, ACarPawn& Car, float Width, float Height)
{
    if (!Panel) return false;
    if (Car.QuickPage==ACarPawn::EQuickPage::Closed &&
        (!Car.bSetupOpen || Car.bHistoryOpen || Car.bControllerMenuOpen)) return false;
    const float S=FMath::Min(Width/1280.f,Height/882.f);
    const float X=(Width-1280*S)*.5f, Y=(Height-882*S)*.5f;
    const FLinearColor Ink(.90f,.96f,.98f), Muted(.48f,.62f,.69f), Mint(.20f,.93f,.70f);
    const FLinearColor Gold(1.f,.67f,.23f), Tile(.025f,.046f,.064f), Track(.075f,.13f,.16f);
    const FLinearColor Dim(.20f,.29f,.33f), Accent(.045f,.28f,.23f);
    auto Box=[&](float L,float T,float W,float H,FLinearColor Color) {
        HUD.DrawRect(Color,X+L*S,Y+T*S,W*S,H*S);
    };
    auto Text=[&](const FString& Value,float L,float T,float Size,FLinearColor Color) {
        HUD.DrawText(Value,Color,X+L*S,Y+T*S,GEngine->GetMediumFont(),Size*S);
    };
    Navigation.Reset();
    auto Button=[&](const FString& Key,const FString& Label,float L,float T,float W,bool Primary=false,bool Active=true) {
        if (Active) {
            const FName Id(*Key);
            Navigation.Add(Id);
            if (Focus==Id) Box(L-2,T-2,W+4,40,Gold);
        }
        Box(L,T,W,36,Active ? (Primary ? Accent : Track) : FLinearColor(.042f,.069f,.084f));
        Text(Label,L+12,T+9,.85f,!Active ? Dim : Primary ? Mint : Ink);
        if (Active) HUD.AddHitBox(FVector2D(X+L*S,Y+T*S),FVector2D(W*S,36*S),FName(*Key),true);
    };
    const bool Idle=Step==EStep::Idle;
    const bool Complete=Draft.Valid(!PedalId.IsEmpty());
    const bool Editable=Connected && Idle;
    HUD.DrawRect(FLinearColor(.007f,.014f,.023f,.96f),0,0,Width,Height);
    Text(TEXT("VEHICLE LAB    /    WINDOWS INPUT"),40,21,.8f,Mint);
    Text(TEXT("Wheel & pedals"),38,43,1.9f,Ink);
    Text(!Connected ? TEXT("WAITING FOR DEVICE") : Enabled ? TEXT("WHEEL ENABLED") : TEXT("CONNECTED"),
        832,52,.9f,Connected ? Mint : Gold);
    Text(TEXT("Arrows / D-pad: move    Enter / A: select    Esc / B: back"),375,52,.75f,Muted);
    Button(TEXT("Back"),TEXT("BACK  /  F2"),1080,40,160);

    Box(40,100,1200,88,Tile);
    Text(TEXT("STEERING DEVICE"),60,111,.78f,Muted);
    Text(TEXT("PEDALS"),588,111,.78f,Muted);
    Button(TEXT("Wheel"),(WheelName.IsEmpty() ? FString(TEXT("No wheel detected")) : WheelName.Left(43))+TEXT("    >"),60,138,510);
    Button(TEXT("Pedals"),(PedalName.IsEmpty() ? FString(TEXT("Connected to wheel")) : PedalName.Left(34))+TEXT("    >"),588,138,428);
    Button(TEXT("Scan"),TEXT("RESCAN DEVICES"),1032,138,188,true);

    Box(40,202,1200,102,Tile);
    Box(40,202,4,102,Connected ? Mint : Gold);
    if (!Connected) {
        Text(TEXT("Connect the wheel and focus the game window."),63,220,1.12f,Ink);
        Text(TEXT("For a G920, check power, USB and Logitech G HUB. Select the wheel above or rescan."),63,261,.87f,Muted);
    } else if (Idle) {
        Text(Complete ? TEXT("Check the live inputs, then save to use this setup.") :
            TEXT("Press and release each pedal once before calibration."),63,220,1.1f,Ink);
        Text(Complete ? TEXT("Full brake sets the travel needed for 100% braking. Steering range sets the travel to full lock.") :
            TEXT("Use separate pedal axes. Leave the pedals released and the wheel centered."),63,262,.84f,Muted);
        Button(TEXT("Start"),Complete ? TEXT("RECALIBRATE") : TEXT("CALIBRATE"),1020,235,198,true);
    } else {
        const TCHAR* Steps[]={TEXT(""),TEXT("Center the wheel and release all pedals."),
            TEXT("Hold the wheel at full left lock."),TEXT("Hold the wheel at full right lock."),
            TEXT("Center the wheel and hold full throttle."),TEXT("Release throttle and press the brake to your preferred maximum."),
            TEXT("Release the brake and press the clutch, or skip.")};
        Text(FString::Printf(TEXT("%d / 6    %s"),int32(Step),Steps[int32(Step)]),63,220,1.f,Ink);
        Text(TEXT("Hold the position and click CAPTURE. Move only the requested control."),63,262,.84f,Muted);
        if (Step==EStep::Clutch) Button(TEXT("Skip"),TEXT("SKIP"),842,235,85);
        Button(TEXT("Capture"),TEXT("CAPTURE"),940,235,136,true);
        Button(TEXT("Cancel"),TEXT("CANCEL"),1088,235,130);
    }

    Box(40,318,584,352,Tile);
    Text(TEXT("LIVE INPUTS"),61,337,.9f,Mint);
    const float Dead=Draft.PedalDead*.01f;
    auto Meter=[&](const TCHAR* Label,int32 Row,float Value,bool Valid,bool Centered=false) {
        const float Top=378+Row*37;
        Text(Label,62,Top,.88f,Ink);
        Box(188,Top+4,320,12,Track);
        if (Centered) Box(347,Top,2,20,Muted);
        if (Connected && Valid) {
            if (Centered) Box(348+160*FMath::Min(0.f,Value),Top+4,160*FMath::Abs(Value),12,Mint);
            else Box(188,Top+4,320*Value,12,Row==2 ? Gold : Mint);
        }
        Text(Connected && Valid ? FString::Printf(TEXT("%.0f%%"),Value*100.f) : FString(TEXT("--")),530,Top,.87f,Muted);
    };
    Meter(TEXT("Steering"),0,Draft.Turn(Sample),Draft.Steering.Valid(),true);
    Meter(TEXT("Throttle"),1,Draft.Gas.Pedal(Sample,Dead),Draft.Gas.Valid());
    Meter(TEXT("Brake"),2,FMath::Min(1.f,Draft.Brake.Pedal(Sample,Dead)*100.f/Draft.BrakePercent),Draft.Brake.Valid());
    Meter(TEXT("Clutch"),3,Draft.Clutch.Pedal(Sample,Dead),Draft.Clutch.Valid());
    Text(TEXT("RAW AXES"),61,538,.78f,Muted);
    const TCHAR* AxisNames[]={TEXT("X"),TEXT("Y"),TEXT("Z"),TEXT("RX"),TEXT("RY"),TEXT("RZ"),TEXT("S1"),TEXT("S2")};
    for (int32 I=0; I<8; ++I) Text(AxisNames[I],174+I*55,538,.78f,Muted);
    auto Strip=[&](float Top,const TCHAR* Label,const float* Axes) {
        Text(Label,62,Top,.8f,Muted);
        for (int32 I=0; I<8; ++I) {
            Box(160+I*55,Top+2,48,13,Track);
            if (Connected) Box(160+I*55,Top+2,48*Axes[I],13,Mint);
        }
    };
    Strip(571,TEXT("Wheel"),Sample.Wheel);
    Strip(597,TEXT("Pedals"),Sample.Pedals);
    int32 Pressed=-1;
    for (int32 B=0; B<128; ++B) if (Sample.Buttons[B]) { Pressed=B; break; }
    Text(Pressed<0 ? TEXT("Press a wheel button to see its number.") :
        FString::Printf(TEXT("Button %d pressed"),Pressed+1),62,633,.82f,Muted);

    Box(638,318,602,352,Tile);
    Text(TEXT("RESPONSE"),658,337,.9f,Mint);
    auto Adjust=[&](const FString& Key,const TCHAR* Label,int32 Value,int32 Col,int32 Row) {
        const float L=658+Col*286, T=372+Row*45;
        Text(Label,L,T+8,.78f,Ink);
        Button(Key+TEXT("Minus"),TEXT("-"),L+129,T,34,false,Editable);
        Text(FString::Printf(TEXT("%d%%"),Value),L+172,T+9,.79f,Mint);
        Button(Key+TEXT("Plus"),TEXT("+"),L+229,T,34,false,Editable);
    };
    Adjust(TEXT("Steer"),TEXT("Center deadzone"),Draft.SteeringDead,0,0);
    Adjust(TEXT("Dead"),TEXT("Pedal deadzone"),Draft.PedalDead,1,0);
    Adjust(TEXT("Lock"),TEXT("Steering range"),Draft.LockPercent,0,1);
    Adjust(TEXT("Pressure"),TEXT("Full brake"),Draft.BrakePercent,1,1);
    Text(TEXT("WHEEL BUTTONS    /    SELECT A BINDING, THEN PRESS"),658,478,.8f,Mint);
    const TCHAR* Labels[]={TEXT("Shift up"),TEXT("Shift down"),TEXT("Reverse"),TEXT("Camera"),TEXT("Restart"),TEXT("Rejoin"),TEXT("Handbrake")};
    static_assert(UE_ARRAY_COUNT(Labels)==FWheelProfile::Count);
    for (int32 I=0; I<FWheelProfile::Count; ++I) {
        const float L=658+I%2*286, T=506+I/2*44;
        Text(Labels[I],L,T+8,.83f,Ink);
        const FString Label=Listening==I ? TEXT("PRESS...") : Draft.Buttons[I]<0 ? FString(TEXT("BIND")) :
            FString::Printf(TEXT("BUTTON %d"),Draft.Buttons[I]+1);
        Button(FString::Printf(TEXT("Bind%d"),I),Label,L+99,T,120,Listening==I,Editable);
        Button(FString::Printf(TEXT("Clear%d"),I),TEXT("x"),L+229,T,34,false,Editable);
    }
    const bool CanForce=Editable && Devices->IsG920(WheelId) && Draft.Steering.Axis==0 && Complete;
    Box(40,684,1200,116,Tile);
    Text(TEXT("G920 FORCE FEEDBACK"),61,697,.84f,Mint);
    FString Hint=TEXT("Start at 5% on the pad. Press END to stop feedback.");
    if (ForceFailed) Hint=TEXT("Force unavailable. Check G HUB and save to retry.");
    else if (!CanForce) Hint=TEXT("Requires a calibrated G920 on the X axis.");
    else if (PeakForce>0) Hint=FString::Printf(TEXT("Peak sent %.0f%% at %d%% strength. END stops feedback."),
        PeakForce*100.f,Saved.ForcePercent);
    else if (Draft.ForcePercent>=50) Hint=TEXT("Strength caps all forces. END stops feedback.");
    Text(Hint,61,730,.80f,ForceFailed ? Gold : Muted);
    Text(TEXT("Weight sets steering effort. Road feel sets bumps and rumble."),61,766,.78f,Muted);
    auto ForceControl=[&](const FString& Key,const TCHAR* Label,int32 Value,int32 Min,int32 Max,float L,float T) {
        Text(Label,L,T+9,.85f,Ink);
        Button(Key+TEXT("Minus"),TEXT("-"),L+102,T,34,false,CanForce && Value>Min);
        Text(Value ? FString::Printf(TEXT("%d%%"),Value) : FString(TEXT("OFF")),L+149,T+9,.83f,Mint);
        Button(Key+TEXT("Plus"),TEXT("+"),L+204,T,34,false,CanForce && Value<Max);
    };
    ForceControl(TEXT("Force"),TEXT("Strength"),Draft.ForcePercent,0,FWheelForce::MaxPercent,622,701);
    ForceControl(TEXT("Weight"),TEXT("Weight"),Draft.Feel.Weight,100,200,622,748);
    ForceControl(TEXT("Road"),TEXT("Road feel"),Draft.Feel.Road,0,100,924,748);
    Button(TEXT("Invert"),Draft.InvertForce ? TEXT("DIRECTION  /  INVERTED") : TEXT("DIRECTION  /  NORMAL"),
        882,701,230,Draft.InvertForce,CanForce && Draft.ForcePercent>0);
    Button(TEXT("NoForce"),TEXT("OFF"),1130,701,90,false,Editable && Draft.ForcePercent>0);
    Button(TEXT("Off"),TEXT("USE KEYBOARD / PAD"),40,818,225);
    if (!Message.IsEmpty()) Text(Message,282,827,.76f,Gold);
    else Text(TEXT("Q selects reverse at rest. Clutch trims throttle in manual mode."),287,827,.82f,Muted);
    Button(TEXT("Save"),TEXT("SAVE & ENABLE"),1020,818,220,true,Editable && Complete && Listening<0);
    if (!Navigation.Contains(Focus)) Focus=TEXT("Back");
    return true;
}
