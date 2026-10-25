#include "UI/CsRoomPageWidget.h"
#include "UI/CsRoomMenuWidget.h"
#include "Components/Button.h"

void UCsRoomPageWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (ViewRoomsButton) ViewRoomsButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::ViewRooms);
    if (CreateRoomButton) CreateRoomButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::OpenCreate);
    if (ConfirmCreateButton) ConfirmCreateButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::ConfirmCreate);
    if (RefreshButton) RefreshButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Refresh);
    if (BackButton) BackButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Back);
    if (DemoRoomsButton) DemoRoomsButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Demo);
    if (ReadyButton) ReadyButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Ready);
    if (StartGameButton) StartGameButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Start);
    if (LeaveRoomButton) LeaveRoomButton->OnClicked.AddUniqueDynamic(this, &UCsRoomPageWidget::Leave);
}

void UCsRoomPageWidget::ViewRooms() { if (Menu.IsValid()) Menu->ShowRooms(); }
void UCsRoomPageWidget::OpenCreate() { if (Menu.IsValid()) Menu->ShowCreateRoom(); }
void UCsRoomPageWidget::ConfirmCreate() { if (Menu.IsValid()) Menu->CreateRoom(); }
void UCsRoomPageWidget::Refresh() { if (Menu.IsValid()) Menu->ShowRooms(); }
void UCsRoomPageWidget::Back() { if (Menu.IsValid()) Menu->GoBack(); }
void UCsRoomPageWidget::Demo() { if (Menu.IsValid()) Menu->LoadDemoRooms(); }
void UCsRoomPageWidget::Ready() { if (Menu.IsValid()) Menu->ToggleReady(); }
void UCsRoomPageWidget::Start() { if (Menu.IsValid()) Menu->StartGame(); }
void UCsRoomPageWidget::Leave() { if (Menu.IsValid()) Menu->LeaveRoom(); }
