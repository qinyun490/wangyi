#include "UI/CsRoomSlotWidget.h"

#include "Components/TextBlock.h"
#include "Components/Button.h"



void UCsRoomSlotWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (JoinButton) JoinButton->OnClicked.AddUniqueDynamic(this, &UCsRoomSlotWidget::HandleJoinClicked);
    SetRoomInfo(DisplayInfo);
}

void UCsRoomSlotWidget::SetRoomInfo(const FRoomInfo& Info)
{
    DisplayInfo = Info;
    if (RoomNameText) RoomNameText->SetText(FText::FromString(Info.RoomName));
    const bool bFull = Info.MaxPlayers <= 0 || Info.CurrentPlayers >= Info.MaxPlayers;
    if (PlayerCountText) PlayerCountText->SetText(FText::FromString(FString::Printf(
        TEXT("%s · %d / %d%s"), *Info.Mode, Info.CurrentPlayers, Info.MaxPlayers, bFull ? TEXT(" · 已满") : TEXT(""))));
    if (JoinButton) JoinButton->SetIsEnabled(!bFull);
}

void UCsRoomSlotWidget::HandleJoinClicked()
{
    if (DisplayInfo.MaxPlayers > 0 && DisplayInfo.CurrentPlayers < DisplayInfo.MaxPlayers)
        OnJoinRequested.Broadcast(RoomIndex);
}
