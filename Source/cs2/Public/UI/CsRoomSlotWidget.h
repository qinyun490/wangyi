// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/CsGameStateBase.h"   // 为了 FRoomInfo
#include "CsRoomSlotWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FCsJoinRoomRequested, int32, RoomIndex);
class UTextBlock;
class UButton;

/**
 * 房间条目:大厅房间列表里的一行,显示房间名、人数,并提供"加入"按钮。
 * 它自己只负责"显示 + 报告被点了",真正的加入逻辑(RPC/跳转)由外层处理。
 */
UCLASS(Blueprintable)
class CS2_API UCsRoomSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable) FCsJoinRoomRequested OnJoinRequested;
	// 房间名
	UPROPERTY(meta = (BindWidget))
	UTextBlock* RoomNameText;

	// 人数(格式:当前/上限)
	UPROPERTY(meta = (BindWidget))
	UTextBlock* PlayerCountText;

	// 加入按钮
	UPROPERTY(meta = (BindWidget))
	UButton* JoinButton;

	// 用房间数据填充这条目的显示
	void SetRoomInfo(const FRoomInfo& Info);

	// 这个条目在房间列表里的序号(点击"加入"时用来定位是哪个房间)
	int32 RoomIndex = -1;

protected:
	
    virtual void NativeConstruct() override;

private:
    FRoomInfo DisplayInfo = FRoomInfo(TEXT(""), 0, 0, TEXT(""));
	// 点击"加入"按钮时调用
	UFUNCTION()
	void HandleJoinClicked();
};
