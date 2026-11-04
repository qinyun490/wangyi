// 系统：UI / 职责：大厅主菜单，管理首页/房间列表/创建/大堂多个页面，房间数据来自ALobbyGameState::Rooms / 信号：OnPreviewGameStarted / 方法：ShowHome, ShowRooms, ShowCreateRoom, CreateRoom, JoinRoom, LeaveRoom, ToggleReady, StartGame, ShowLobby, LoadDemoRooms, GoBack / 依赖：URoomPageWidget, ALobbyGameState, URoomSlotWidget
// 挂载场景：大厅菜单UI
#pragma once

#include "CoreMinimal.h"
#include "UI/RoomPageWidget.h"
#include "Game/LobbyGameState.h"
#include "RoomMenuWidget.generated.h"

class URoomSlotWidget;

UCLASS(Blueprintable)
class WANGYI_API URoomMenuWidget : public URoomPageWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<URoomPageWidget> RoomsWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<URoomPageWidget> CreateRoomWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<URoomPageWidget> LobbyWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<URoomSlotWidget> RoomSlotWidgetClass;

	UFUNCTION(BlueprintCallable) void ShowHome();
	UFUNCTION(BlueprintCallable) void ShowRooms();
	UFUNCTION(BlueprintCallable) void ShowCreateRoom();
	UFUNCTION(BlueprintCallable) void CreateRoom();
	UFUNCTION(BlueprintCallable) void JoinRoom(int32 Index);
	UFUNCTION(BlueprintCallable) void LeaveRoom();
	UFUNCTION(BlueprintCallable) void ToggleReady();
	UFUNCTION(BlueprintCallable) void StartGame();
	UFUNCTION(BlueprintCallable) void ShowLobby();
	UFUNCTION(BlueprintCallable) void LoadDemoRooms();
	UFUNCTION(BlueprintCallable) void GoBack();
	UFUNCTION(BlueprintImplementableEvent, Category = "Rooms") void OnPreviewGameStarted();
	UFUNCTION(BlueprintPure) int32 GetPage() const { return Page; }
	UFUNCTION(BlueprintPure) int32 GetRoomCount() const;
	UFUNCTION(BlueprintPure) bool IsHost() const { return bHost; }
	UFUNCTION(BlueprintPure) bool IsReady() const { return bReady; }
	URoomPageWidget* GetActivePageWidget() const { return CurrentPage; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	bool PresentPage(TSubclassOf<URoomPageWidget> WidgetClass, int32 NewPage);
	void RebuildRoomList();
	void RefreshLobby();
	void ShowError(const FString& Message);
	void ResetMembership();
	void SetMenuInput();
	void TrySubscribeRoomsChanged();

	// 服务器房间列表变化时(客户端 OnRep 广播),刷新列表页
	UFUNCTION()
	void HandleRoomsChanged();

	UPROPERTY(Transient) TObjectPtr<URoomPageWidget> CurrentPage;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<URoomPageWidget>> Pages;

	// 我当前所在房间的信息(创建时本地构造、加入时从 GameState 复制),供大堂页显示
	FRoomInfo MyRoom;

	int32 Page = 0;
	int32 ActiveRoom = INDEX_NONE;
	bool bHost = false;
	bool bReady = false;
	bool bSubscribed = false;
};
