// 系统：UI / 职责：大厅主菜单，管理首页/房间列表/创建/大堂多个页面，房间数据来自ALobbyGameState::Rooms / 信号：OnPreviewGameStarted / 方法：ShowHome, ShowRooms, ShowCreateRoom, CreateRoom, JoinRoom, LeaveRoom, ToggleReady, StartGame, ShowLobby, LoadDemoRooms, GoBack / 依赖：URoomPageWidget, ALobbyGameState, URoomSlotWidget
// 挂载场景：大厅菜单UI
#pragma once

#include "CoreMinimal.h"
#include "UI/RoomPageWidget.h"
#include "Game/LobbyGameState.h"
#include "RoomMenuWidget.generated.h"

class URoomSlotWidget;

UCLASS(Blueprintable, meta=(DisplayName="房间菜单"))
class WANGYI_API URoomMenuWidget : public URoomPageWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="房间|蓝图", meta=(DisplayName="房间列表控件类")) TSubclassOf<URoomPageWidget> RoomsWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="房间|蓝图", meta=(DisplayName="创建房间控件类")) TSubclassOf<URoomPageWidget> CreateRoomWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="房间|蓝图", meta=(DisplayName="房间大厅控件类")) TSubclassOf<URoomPageWidget> LobbyWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="房间|蓝图", meta=(DisplayName="房间条目控件类")) TSubclassOf<URoomSlotWidget> RoomSlotWidgetClass;

	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="显示首页")) void ShowHome();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="显示房间列表")) void ShowRooms();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="显示创建房间界面")) void ShowCreateRoom();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="创建房间")) void CreateRoom();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="加入房间")) void JoinRoom(UPARAM(DisplayName="房间序号") int32 Index);
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="离开房间")) void LeaveRoom();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="切换准备状态")) void ToggleReady();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="开始游戏")) void StartGame();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="显示房间大厅")) void ShowLobby();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="载入示例房间")) void LoadDemoRooms();
	UFUNCTION(BlueprintCallable, Category="房间菜单", meta=(DisplayName="返回上页")) void GoBack();
	UFUNCTION(BlueprintImplementableEvent, Category="房间", meta=(DisplayName="预览对局开始时")) void OnPreviewGameStarted();
	UFUNCTION(BlueprintPure, Category="房间菜单", meta=(DisplayName="获取当前页面")) int32 GetPage() const { return Page; }
	UFUNCTION(BlueprintPure, Category="房间菜单", meta=(DisplayName="获取房间数量")) int32 GetRoomCount() const;
	UFUNCTION(BlueprintPure, Category="房间菜单", meta=(DisplayName="是否房主")) bool IsHost() const { return bHost; }
	UFUNCTION(BlueprintPure, Category="房间菜单", meta=(DisplayName="是否已准备")) bool IsReady() const { return bReady; }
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
