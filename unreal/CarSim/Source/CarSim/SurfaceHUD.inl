const float Left=X,High=Upper;
const FVector Pos=SurfaceLab::Local(C->GetActorLocation());
const int LaneNo=SurfaceLab::Lane(Pos.Y);
const float Side=Pos.Y-SurfaceLab::Center(LaneNo);
box(Left,High,371,126,Slate);
box(Left,High,4,126,Mint);
text(FString::Printf(TEXT("SURFACE LAB    %02d / %02d"),LaneNo+1,SurfaceLab::Count),Left+16,High+10,Mint,.90f);
text(FMath::Abs(Side)>9.f || FMath::Abs(Pos.X)>245.?TEXT("Gravel runoff"):SurfaceLab::Title(LaneNo),Left+16,High+38,Ink,.96f);
text(FString::Printf(TEXT("%s tires    /    %s    /    %s"),CarTires::Name(C->TireType),CarTires::BalanceName(C->DirtBalance),C->SelectedCarName()),Left+16,High+68,Muted,.85f);
text(FString::Printf(TEXT("%.0f m     Offset  %+.2f m"),Pos.X+200.,Side),Left+16,High+95,Ink,.82f);
const float Right=Width-356;
box(Right,High,328,210,Slate);
text(TEXT("TIRE"),Right+14,High+11,Muted,.76f);
text(TEXT("PATCH"),Right+60,High+11,Muted,.76f);
text(TEXT("SLIP m/s"),Right+192,High+11,Muted,.76f);
text(TEXT("LOAD kN"),Right+257,High+11,Muted,.76f);
for(int I=0;I<4;++I){
    const auto& Tire=Movement->GetWheelState(I);
    const float Y=High+41+I*39;
    const auto Mix=Tire.bInContact?SurfaceLab::FromWorld(Tire.ContactPoint):SurfaceLab::FMix{};
    const auto Read=C->ReadCorner(I);
    text(I==0?TEXT("FL"):I==1?TEXT("FR"):I==2?TEXT("RL"):TEXT("RR"),Right+14,Y,Ink,.82f);
    text(FString(Tire.bInContact?Mix.Label():TEXT("air")).Replace(TEXT("_"),TEXT(" ")),Right+60,Y,!Tire.bInContact?Muted:Mix.Wet>0?FLinearColor(.38f,.78f,1.f):Mix.Soil>.4?Amber:Mint,.80f);
    const float Delta=Tire.bInContact?FMath::Abs(Tire.SlipMagnitude)*.01f:0.f;
    text(FString::Printf(TEXT("%.1f"),Delta),Right+192,Y,Delta>2?Amber:Ink,.82f);
    text(FString::Printf(TEXT("%.1f"),Read.LoadN*.001f),Right+264,Y,Ink,.82f);
    box(Right+14,Y+24,296,3,Panel);
    box(Right+14,Y+24,296*FMath::Clamp(Delta/6.f,0.f,1.f),3,Delta>2?Amber:Mint);
}

box(X,Top,305,128,Slate);
box(X,Top,4,128,Fire);
text(TEXT("6  Next lane      7  Previous"),X+15,Top+13,Ink,.85f);
text(TEXT("8  Change tires      R  Reset"),X+15,Top+42,Ink,.85f);
text(TEXT("F6  Telemetry     3  Dirt pad"),X+15,Top+70,Muted,.78f);
text(TEXT("Orange gates every 100 m"),X+15,Top+96,Amber,.76f);
