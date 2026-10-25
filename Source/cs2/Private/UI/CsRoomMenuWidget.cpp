// Fill out your copyright notice in the Description page of Project Settings.


#include "UI/CsRoomMenuWidget.h"
#include "UI/CsRoomSlotWidget.h"
#include "Player/CsPlayerController.h"
#include "Game/CsGameStateBase.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "GameFramework/PlayerController.h"

void UCsRoomMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetMenu(this);
	CurrentPage = this;
}

void UCsRoomMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetMenuInput();
	TrySubscribeRoomsChanged();
}

void UCsRoomMenuWidget::NativeDestruct()
{
	// 解绑委托,避免悬空回调
	if (bSubscribed)
	{
		if (ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>())
		{
			GS->OnRoomsChanged.RemoveDynamic(this, &UCsRoomMenuWidget::HandleRoomsChanged);
		}
		bSubscribed = false;
	}

	for (auto& Pair : Pages)
	{
		if (Pair.Value) Pair.Value->RemoveFromParent();
	}
	Pages.Empty();
	ResetMembership();
	CurrentPage = this;
	Page = 0;

	if (APlayerController* PC = GetOwningPlayer())
	{
		if (PC->IsLocalController())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
	}
	Super::NativeDestruct();
}

void UCsRoomMenuWidget::SetMenuInput()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = true;
		FInputModeUIOnly Input;
		Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Input);
	}
}

void UCsRoomMenuWidget::TrySubscribeRoomsChanged()
{
	if (bSubscribed) return;
	if (ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>())
	{
		GS->OnRoomsChanged.AddDynamic(this, &UCsRoomMenuWidget::HandleRoomsChanged);
		bSubscribed = true;
	}
}

void UCsRoomMenuWidget::HandleRoomsChanged()
{
	// 服务器改过房间列表(客户端已收到复制);若正停在列表页,重建它
	if (Page == 1) RebuildRoomList();
}

void UCsRoomMenuWidget::ShowError(const FString& Message)
{
	if (CurrentPage)
	{
		UTextBlock* Label = CurrentPage->ErrorText ? CurrentPage->ErrorText.Get() : CurrentPage->StatusText.Get();
		if (Label) Label->SetText(FText::FromString(Message));
	}
	UE_LOG(LogTemp, Warning, TEXT("Room UI: %s"), *Message);
}

bool UCsRoomMenuWidget::PresentPage(TSubclassOf<UCsRoomPageWidget> WidgetClass, int32 NewPage)
{
	if (!WidgetClass)
	{
		ShowError(TEXT("请在首页蓝图 Class Defaults 中配置对应的房间页面蓝图。"));
		return false;
	}
	UCsRoomPageWidget* Next = Pages.FindRef(NewPage);
	if (!Next)
	{
		Next = CreateWidget<UCsRoomPageWidget>(this, WidgetClass);
		if (!Next) return false;
		Next->SetMenu(this);
		Pages.Add(NewPage, Next);
	}
	if (CurrentPage && CurrentPage != Next) CurrentPage->SetVisibility(ESlateVisibility::Collapsed);
	CurrentPage = Next;
	Page = NewPage;
	if (GetOwningLocalPlayer() && !Next->IsInViewport()) Next->AddToViewport(101);
	Next->SetVisibility(ESlateVisibility::Visible);
	if (Next->ErrorText) Next->ErrorText->SetText(FText::GetEmpty());
	SetMenuInput();
	return true;
}

void UCsRoomMenuWidget::ResetMembership()
{
	// 本地只重置「我在不在房里」的状态;房间列表本身是服务器权威,不由这里增删
	ActiveRoom = INDEX_NONE;
	bHost = bReady = false;
	MyRoom = FRoomInfo();
}

void UCsRoomMenuWidget::ShowHome()
{
	ResetMembership();
	if (CurrentPage && CurrentPage != this) CurrentPage->SetVisibility(ESlateVisibility::Collapsed);
	CurrentPage = this;
	Page = 0;
	SetVisibility(ESlateVisibility::Visible);
	SetMenuInput();
}

void UCsRoomMenuWidget::RebuildRoomList()
{
	if (!CurrentPage || Page != 1) return;
	UPanelWidget* List = CurrentPage->RoomList;
	if (!List) { ShowError(TEXT("房间列表蓝图缺少 RoomList 容器。")); return; }

	List->ClearChildren();

	const ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>();
	const TArray<FRoomInfo>& Rooms = GS ? GS->Rooms : TArray<FRoomInfo>();

	if (CurrentPage->StatusText)
	{
		CurrentPage->StatusText->SetText(FText::FromString(
			Rooms.IsEmpty() ? TEXT("暂无房间,可点「创建房间」开一个。") : TEXT("")));
	}

	if (!Rooms.IsEmpty() && !RoomSlotWidgetClass)
	{
		ShowError(TEXT("请配置 RoomSlotWidgetClass 为房间条目蓝图。"));
		return;
	}

	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		UCsRoomSlotWidget* Row = CreateWidget<UCsRoomSlotWidget>(this, RoomSlotWidgetClass);
		if (!Row) continue;
		Row->RoomIndex = Index;
		Row->SetRoomInfo(Rooms[Index]);
		Row->OnJoinRequested.AddDynamic(this, &UCsRoomMenuWidget::JoinRoom);
		List->AddChild(Row);
	}
}

void UCsRoomMenuWidget::ShowRooms()
{
	if (ActiveRoom != INDEX_NONE || !PresentPage(RoomsWidgetClass, 1)) return;
	TrySubscribeRoomsChanged();
	RebuildRoomList();
}

void UCsRoomMenuWidget::LoadDemoRooms()
{
	// 演示入口:通过服务器加两条房间,复制回来后列表自动刷新
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (ACsPlayerController* CsPC = Cast<ACsPlayerController>(PC))
		{
			CsPC->ServerCreateRoom(FRoomInfo(TEXT("演示房 · 可加入"), 1, 5, TEXT(""), TEXT("死亡竞赛")));
			CsPC->ServerCreateRoom(FRoomInfo(TEXT("演示房 · 已满员"), 5, 5, TEXT(""), TEXT("爆破模式")));
		}
	}
}

void UCsRoomMenuWidget::ShowCreateRoom()
{
	if (ActiveRoom != INDEX_NONE || !PresentPage(CreateRoomWidgetClass, 2)) return;
	if (!CurrentPage->NameInput || !CurrentPage->ModeInput || !CurrentPage->CapacityInput)
	{
		ShowError(TEXT("创建蓝图需要 NameInput、ModeInput、CapacityInput 控件。"));
		return;
	}
	if (CurrentPage->ModeInput->GetOptionCount() == 0)
	{
		CurrentPage->ModeInput->AddOption(TEXT("死亡竞赛"));
		CurrentPage->ModeInput->AddOption(TEXT("爆破模式"));
	}
	if (CurrentPage->CapacityInput->GetOptionCount() == 0)
	{
		for (const TCHAR* Count : { TEXT("2"), TEXT("5"), TEXT("10") }) CurrentPage->CapacityInput->AddOption(Count);
	}
	if (CurrentPage->ModeInput->GetSelectedIndex() == INDEX_NONE) CurrentPage->ModeInput->SetSelectedIndex(0);
	if (CurrentPage->CapacityInput->GetSelectedIndex() == INDEX_NONE) CurrentPage->CapacityInput->SetSelectedIndex(0);
}

void UCsRoomMenuWidget::CreateRoom()
{
	if (Page != 2 || ActiveRoom != INDEX_NONE || !CurrentPage || !CurrentPage->NameInput ||
		!CurrentPage->ModeInput || !CurrentPage->CapacityInput) return;

	const FString Name = CurrentPage->NameInput->GetText().ToString().TrimStartAndEnd();
	if (Name.IsEmpty() || Name.Len() > 24) { ShowError(TEXT("请输入 1–24 个字符的房间名称。")); return; }

	int32 Capacity = 0;
	const FString Mode = CurrentPage->ModeInput->GetSelectedOption();
	if (!LexTryParseString(Capacity, *CurrentPage->CapacityInput->GetSelectedOption()) ||
		Capacity < 2 || Capacity > 10 || Mode.IsEmpty())
	{
		ShowError(TEXT("请选择模式和 2–10 的整数人数上限。"));
		return;
	}

	// 构造房间信息,发给服务器(服务器权威加进 GameState)
	FRoomInfo Room;
	Room.RoomName = Name;
	Room.Mode = Mode;
	Room.MaxPlayers = Capacity;
	Room.CurrentPlayers = 1;   // 房主自己

	if (APlayerController* PC = GetOwningPlayer())
	{
		if (ACsPlayerController* CsPC = Cast<ACsPlayerController>(PC))
		{
			CsPC->ServerCreateRoom(Room);
		}
	}

	// 本地切到大堂页(占位;多人同步的「准备/开始」后续再接)
	if (!PresentPage(LobbyWidgetClass, 3)) return;
	MyRoom = Room;
	bHost = bReady = true;
	RefreshLobby();
}

void UCsRoomMenuWidget::JoinRoom(int32 Index)
{
	if (Page != 1 || ActiveRoom != INDEX_NONE) return;

	const ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>();
	if (!GS || !GS->Rooms.IsValidIndex(Index)) return;
	if (GS->Rooms[Index].CurrentPlayers >= GS->Rooms[Index].MaxPlayers) return;

	MyRoom = GS->Rooms[Index];
	ActiveRoom = Index;

	// 请求服务器加入(服务器会让本客户端 travel 到对战地图)
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (ACsPlayerController* CsPC = Cast<ACsPlayerController>(PC))
		{
			CsPC->ServerJoinRoom(Index);
		}
	}

	// 本地切到大堂页(占位;travel 发生后切地图会销毁本 UI)
	if (PresentPage(LobbyWidgetClass, 3))
	{
		bHost = bReady = false;
		RefreshLobby();
	}
}

void UCsRoomMenuWidget::RefreshLobby()
{
	if (!CurrentPage) return;
	if (CurrentPage->RoomNameText) CurrentPage->RoomNameText->SetText(FText::FromString(MyRoom.RoomName));
	if (CurrentPage->RoomDetailsText) CurrentPage->RoomDetailsText->SetText(FText::FromString(
		FString::Printf(TEXT("%s · BattleMap · %d / %d"), *MyRoom.Mode, MyRoom.CurrentPlayers, MyRoom.MaxPlayers)));
	if (CurrentPage->PlayersText) CurrentPage->PlayersText->SetText(FText::FromString(bHost ?
		TEXT("你 · 房主 / 已准备") : TEXT("已加入,等待开始")));
	if (CurrentPage->ReadyText) CurrentPage->ReadyText->SetText(FText::FromString(bReady ? TEXT("取消准备") : TEXT("准备")));
	if (CurrentPage->ReadyButton) CurrentPage->ReadyButton->SetIsEnabled(!bHost && Page == 3);
	if (CurrentPage->StartGameButton) CurrentPage->StartGameButton->SetIsEnabled(bHost && Page == 3);
	if (CurrentPage->StatusText) CurrentPage->StatusText->SetText(FText::FromString(Page == 4 ?
		TEXT("开始按钮已触发。仅本地交互预览,未进入对局。") : TEXT("本地 UI 预览,准备/开始状态还未联网同步。")));
}

void UCsRoomMenuWidget::ShowLobby()
{
	if (ActiveRoom != INDEX_NONE && PresentPage(LobbyWidgetClass, 3)) RefreshLobby();
}

void UCsRoomMenuWidget::ToggleReady()
{
	if (Page != 3 || bHost || ActiveRoom == INDEX_NONE) return;
	bReady = !bReady;
	RefreshLobby();
}

void UCsRoomMenuWidget::LeaveRoom()
{
	if (ActiveRoom == INDEX_NONE) return;
	ResetMembership();
	ShowRooms();
}

void UCsRoomMenuWidget::GoBack()
{
	if (Page == 1) ShowHome();
	else if (Page == 2) ShowRooms();
	else if (Page == 4) ShowLobby();
	else if (Page == 3) LeaveRoom();
}

void UCsRoomMenuWidget::StartGame()
{
	if (Page != 3 || !bHost) return;
	Page = 4;
	RefreshLobby();
	OnPreviewGameStarted();
}

int32 UCsRoomMenuWidget::GetRoomCount() const
{
	const ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>();
	return GS ? GS->Rooms.Num() : 0;
}
