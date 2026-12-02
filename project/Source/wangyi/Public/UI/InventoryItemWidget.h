// 系统：UI / 职责：背包单个物品块，显示图标，作为拖拽起点 / 信号：OnDataUpdated / 方法：SetData, OnDataUpdated, NativeOnMouseButtonDown, NativeOnDragDetected / 依赖：UUserWidget, FInventoryItem, UTexture2D
// 挂载场景：背包面板中
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemTypes.h"
#include "InventoryItemWidget.generated.h"

UCLASS(meta=(DisplayName="背包物品控件"))
class WANGYI_API UInventoryItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category="背包", meta=(DisplayName="物品数据"))
	FInventoryItem ItemData;

	UPROPERTY(BlueprintReadOnly, Category="背包", meta=(DisplayName="物品图标"))
	UTexture2D* Icon = nullptr;

	// 由面板调用，设置数据后触发 OnDataUpdated 让蓝图刷新图标/数量
	UFUNCTION(BlueprintCallable, Category="背包", meta=(DisplayName="设置物品数据"))
	void SetData(UPARAM(DisplayName="物品数据") const FInventoryItem& InItem, UPARAM(DisplayName="物品图标") UTexture2D* InIcon);

	// 蓝图实现：拿到 ItemData / Icon 后更新自己的显示
	UFUNCTION(BlueprintImplementableEvent, Category="背包", meta=(DisplayName="物品数据更新时"))
	void OnDataUpdated();

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
};