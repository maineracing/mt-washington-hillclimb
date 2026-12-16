#include "CarLab.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

FString ACarPawn::SetupTip(int32 Row) const
{
    static const TCHAR* Tips[]={
        TEXT("Less mass helps acceleration and braking."),
        TEXT("More front weight loads the front tires."),
        TEXT("Lower the center of gravity to reduce roll."),
        TEXT("Keep this at zero for even left and right turns."),
        TEXT("Softer front springs can help on rough turns."),
        TEXT("Softer rear springs can calm a loose rear."),
        TEXT("Raise front damping if the nose keeps bouncing."),
        TEXT("Raise rear damping if the tail keeps bouncing."),
        TEXT("Add bump travel for hard landings."),
        TEXT("More droop helps tires follow dips and crests."),
        TEXT("Start at 1.00x to compare tire types."),
        TEXT("Raise the limit for tight turns or countersteer."),
        TEXT("Engine torque changes only the Lab car."),
        TEXT("More front torque increases pedal braking."),
        TEXT("Too much rear torque can cause rear lock."),
        TEXT("More front bias helps prevent rear lock."),
        TEXT("Racing for pavement. Dirt for loose surfaces."),
        TEXT("Stable resists slides. Loose helps rotation."),
        TEXT("Raise TC to reduce wheelspin under power."),
        TEXT("Higher ABS intervenes earlier under braking."),
        TEXT("Engine volume is shared across all setups."),
        TEXT("Tire volume is shared across all setups.")
    };
    static_assert(UE_ARRAY_COUNT(Tips)==GarageRowCount);
    return Tips[FMath::Clamp(Row,0,GarageRowCount-1)];
}

// Keep names in JSON. Editing a label never changes a path or the live tuning.
void ACarPawn::BeginRenameSetup()
{
    if(RenamePanel || QuickPage!=EQuickPage::Setups)return;
    if(SlotDetails[SetupSlot].IsEmpty()){SlotMessage=TEXT("Save a setup here first.");return;}
    auto* Viewport=GetWorld()?GetWorld()->GetGameViewport():nullptr;
    if(!Viewport || !FSlateApplication::IsInitialized())return;
    const TWeakObjectPtr<ACarPawn> Pawn(this);
    auto Finish=[Pawn](bool Accept){
        if(!Pawn.IsValid() || !Pawn->NameEditor)return;
        const FString Text=Pawn->NameEditor->GetText().ToString();
        Pawn->EndRenameSetup();
        if(Accept)Pawn->RenameSetup(Text);
    };
    RenamePanel=SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.004f,.01f,.015f,.88f))
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox).WidthOverride(400)
            [
                SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().Padding(0,8)
                [SNew(STextBlock).Text(FText::FromString(TEXT("Rename saved setup   /   30 characters")))]
                +SVerticalBox::Slot().AutoHeight().Padding(0,8)
                [
                    SAssignNew(NameEditor,SEditableTextBox)
                    .Text(FText::FromString(SlotSummary[SetupSlot]))
                    .SelectAllTextWhenFocused(true)
                    .OnKeyDownHandler_Lambda([Finish](const FGeometry&,const FKeyEvent& Event){
                        if(Event.GetKey()==EKeys::Escape){Finish(false);return FReply::Handled();}
                        return FReply::Unhandled();
                    })
                    .OnTextCommitted_Lambda([Finish](const FText&,ETextCommit::Type How){
                        if(How==ETextCommit::OnEnter)Finish(true);
                    })
                ]
                +SVerticalBox::Slot().AutoHeight().Padding(0,8)
                [
                    SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().Padding(0,0,5,0)
                    [SNew(SButton).HAlign(HAlign_Center).Text(FText::FromString(TEXT("Cancel   Esc")))
                        .OnClicked_Lambda([Finish](){Finish(false);return FReply::Handled();})]
                    +SHorizontalBox::Slot().Padding(5,0,0,0)
                    [SNew(SButton).HAlign(HAlign_Center).Text(FText::FromString(TEXT("Rename   Enter")))
                        .OnClicked_Lambda([Finish](){Finish(true);return FReply::Handled();})]
                ]
            ]
        ];
    Viewport->AddViewportWidgetContent(RenamePanel.ToSharedRef(),100);
    FSlateApplication::Get().SetKeyboardFocus(NameEditor,EFocusCause::SetDirectly);
}

void ACarPawn::EndRenameSetup()
{
    if(!RenamePanel)return;
    if(auto* Viewport=GetWorld()?GetWorld()->GetGameViewport():nullptr)Viewport->RemoveViewportWidgetContent(RenamePanel.ToSharedRef());
    RenamePanel.Reset();
    NameEditor.Reset();
    if(FSlateApplication::IsInitialized())FSlateApplication::Get().SetAllUserFocusToGameViewport();
}
