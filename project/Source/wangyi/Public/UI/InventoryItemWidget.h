// 系统：UI / 职责：背包单个物品块，显示图标，作为拖拽起点 / 信号：OnDataUpdated / 方法：SetData, OnDataUpdated, NativeOnMouseButtonDown, NativeOnDragDetected / 依赖：UUserWidget, FInventoryItem, UTexture2D
// 挂载场景：背包面板中
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemTypes.h"
#include "InventoryItemWidget.generated.h"

UCLASS()
class WANGYI_API UInventoryItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	FInventoryItem ItemData;

	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	UTexture2D* Icon = nullptr;

	// 由面板调用，设置数据后触发 OnDataUpdated 让蓝图刷新图标/数量
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void SetData(const FInventoryItem& InItem, UTexture2D* InIcon);

	// 蓝图实现：拿到 ItemData / Icon 后更新自己的显示
	UFUNCTION(BlueprintImplementableEvent, Category = "Inventory")
	void OnDataUpdated();

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
};
