#include "UI/RoomPageWidget.h"
#include "UI/RoomMenuWidget.h"
#include "Components/Button.h"

void URoomPageWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (ViewRoomsButton) ViewRoomsButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::ViewRooms);
    if (CreateRoomButton) CreateRoomButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::OpenCreate);
    if (ConfirmCreateButton) ConfirmCreateButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::ConfirmCreate);
    if (RefreshButton) RefreshButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Refresh);
    if (BackButton) BackButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Back);
    if (DemoRoomsButton) DemoRoomsButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Demo);
    if (ReadyButton) ReadyButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Ready);
    if (StartGameButton) StartGameButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Start);
    if (LeaveRoomButton) LeaveRoomButton->OnClicked.AddUniqueDynamic(this, &URoomPageWidget::Leave);
}

void URoomPageWidget::ViewRooms() { if (Menu.IsValid()) Menu->ShowRooms(); }
void URoomPageWidget::OpenCreate() { if (Menu.IsValid()) Menu->ShowCreateRoom(); }
void URoomPageWidget::ConfirmCreate() { if (Menu.IsValid()) Menu->CreateRoom(); }
void URoomPageWidget::Refresh() { if (Menu.IsValid()) Menu->ShowRooms(); }
void URoomPageWidget::Back() { if (Menu.IsValid()) Menu->GoBack(); }
void URoomPageWidget::Demo() { if (Menu.IsValid()) Menu->LoadDemoRooms(); }
void URoomPageWidget::Ready() { if (Menu.IsValid()) Menu->ToggleReady(); }
void URoomPageWidget::Start() { if (Menu.IsValid()) Menu->StartGame(); }
void URoomPageWidget::Leave() { if (Menu.IsValid()) Menu->LeaveRoom(); }
void URoomPageWidget::SetMenu(URoomMenuWidget* InMenu)
{
    Menu = InMenu;
}
