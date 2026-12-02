// 系统：UI / 职责：背包拖拽payload，跨widget传递"拖的是哪个物品、从哪来" / 信号：无 / 方法：无 / 依赖：UDragDropOperation
// 挂载场景：背包拖拽操作
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "ItemDragDropOperation.generated.h"

UCLASS(meta=(DisplayName="物品拖拽操作"))
class WANGYI_API UItemDragDropOperation : public UDragDropOperation
{
	GENERATED_BODY()

public:
	// 被拖拽物品的 UID
	UPROPERTY(BlueprintReadWrite, Category="拖拽", meta=(DisplayName="物品实例编号"))
	int32 ItemUID = -1;

	// 来源是否专用槽位
	UPROPERTY(BlueprintReadWrite, Category="拖拽", meta=(DisplayName="来自专用槽位"))
	bool bFromSlot = false;

	UPROPERTY(BlueprintReadWrite, Category="拖拽", meta=(DisplayName="来源槽位序号"))
	int32 SourceSlotIndex = -1;

	UPROPERTY(BlueprintReadWrite, Category="拖拽", meta=(DisplayName="来源列"))
	int32 SourceGridX = 0;

	UPROPERTY(BlueprintReadWrite, Category="拖拽", meta=(DisplayName="来源行"))
	int32 SourceGridY = 0;
};