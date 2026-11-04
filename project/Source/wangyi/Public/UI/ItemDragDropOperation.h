// 系统：UI / 职责：背包拖拽payload，跨widget传递"拖的是哪个物品、从哪来" / 信号：无 / 方法：无 / 依赖：UDragDropOperation
// 挂载场景：背包拖拽操作
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "ItemDragDropOperation.generated.h"

UCLASS()
class WANGYI_API UItemDragDropOperation : public UDragDropOperation
{
	GENERATED_BODY()

public:
	// 被拖拽物品的 UID
	UPROPERTY(BlueprintReadWrite, Category = "DragDrop")
	int32 ItemUID = -1;

	// 来源是否专用槽位
	UPROPERTY(BlueprintReadWrite, Category = "DragDrop")
	bool bFromSlot = false;

	UPROPERTY(BlueprintReadWrite, Category = "DragDrop")
	int32 SourceSlotIndex = -1;

	UPROPERTY(BlueprintReadWrite, Category = "DragDrop")
	int32 SourceGridX = 0;

	UPROPERTY(BlueprintReadWrite, Category = "DragDrop")
	int32 SourceGridY = 0;
};
