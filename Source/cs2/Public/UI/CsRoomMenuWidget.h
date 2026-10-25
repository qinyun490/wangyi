// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UI/CsRoomPageWidget.h"
#include "Game/CsGameStateBase.h"
#include "CsRoomMenuWidget.generated.h"

class UCsRoomSlotWidget;

/**
 * 大厅主菜单:管理首页/房间列表/创建/大堂多个页面。
 * 房间数据来自服务器复制的 ACsGameStateBase::Rooms,创建/加入走 PlayerController 的 RPC。
 */
UCLASS(Blueprintable)
class CS2_API UCsRoomMenuWidget : public UCsRoomPageWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<UCsRoomPageWidget> RoomsWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<UCsRoomPageWidget> CreateRoomWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<UCsRoomPageWidget> LobbyWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms|Blueprints") TSubclassOf<UCsRoomSlotWidget> RoomSlotWidgetClass;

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
	UCsRoomPageWidget* GetActivePageWidget() const { return CurrentPage; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	bool PresentPage(TSubclassOf<UCsRoomPageWidget> WidgetClass, int32 NewPage);
	void RebuildRoomList();
	void RefreshLobby();
	void ShowError(const FString& Message);
	void ResetMembership();
	void SetMenuInput();
	void TrySubscribeRoomsChanged();

	// 服务器房间列表变化时(客户端 OnRep 广播),刷新列表页
	UFUNCTION()
	void HandleRoomsChanged();

	UPROPERTY(Transient) TObjectPtr<UCsRoomPageWidget> CurrentPage;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<UCsRoomPageWidget>> Pages;

	// 我当前所在房间的信息(创建时本地构造、加入时从 GameState 复制),供大堂页显示
	FRoomInfo MyRoom;

	int32 Page = 0;
	int32 ActiveRoom = INDEX_NONE;
	bool bHost = false;
	bool bReady = false;
	bool bSubscribed = false;
};
