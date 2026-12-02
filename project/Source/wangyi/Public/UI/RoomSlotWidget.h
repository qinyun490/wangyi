// 系统：UI / 职责：房间条目，显示房间名、人数，提供"加入"按钮，只负责显示+报告被点击 / 信号：OnJoinRequested / 方法：SetRoomInfo, NativeConstruct, HandleJoinClicked / 依赖：UUserWidget, ALobbyGameState（FRoomInfo）, UTextBlock, UButton
// 挂载场景：房间列表中
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Game/LobbyGameState.h"   // 为了 FRoomInfo
#include "RoomSlotWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJoinRoomRequested, int32, RoomIndex);
class UTextBlock;
class UButton;

UCLASS(Blueprintable, meta=(DisplayName="房间条目"))
class WANGYI_API URoomSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable, meta=(DisplayName="请求加入时")) FJoinRoomRequested OnJoinRequested;
	// 房间名
	UPROPERTY(meta = (DisplayName="房间名称文字", BindWidget))
	UTextBlock* RoomNameText;

	// 人数(格式:当前/上限)
	UPROPERTY(meta = (DisplayName="玩家人数文字", BindWidget))
	UTextBlock* PlayerCountText;

	// 加入按钮
	UPROPERTY(meta = (DisplayName="加入按钮", BindWidget))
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
