// 系统：UI / 职责：背包面板基类，渲染物品格并处理拖拽落点（移动/交换/堆叠/丢弃），布局由蓝图子类提供 / 信号：OnItemDiscarded / 方法：Refresh, CreateItemWidget, PlaceInCanvas, ShowHighlight, ClearHighlight, HitTestSlot, HitTestGrid, InDiscard / 依赖：UUserWidget, UInventoryComponent, UInventoryItemWidget, UItemDragDropOperation
// 挂载场景：背包面板 Widget（蓝图子类放 CanvasPanel 命名 ItemCanvas、Image 命名 Highlight，然后调 Refresh()）
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Inventory/ItemTypes.h"
#include "InventoryPanelWidget.generated.h"

class UCanvasPanel;
class UImage;
class UInventoryComponent;
class UInventoryItemWidget;

UCLASS(meta=(DisplayName="背包面板"))
class WANGYI_API UInventoryPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 每格像素尺寸
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="格子尺寸"))
	float CellSize = 64.f;

	// 网格区左上角在面板里的像素位置
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="网格起点"))
	FVector2D GridOrigin = FVector2D::ZeroVector;

	// 各专用槽位左上角像素位置（顺序对应 InventoryComponent->Slots）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="槽位位置"))
	TArray<FVector2D> SlotPositions;

	// 丢弃区（一个矩形区域，拖到这里 = 丢弃）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="丢弃区起点"))
	FVector2D DiscardOrigin = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="丢弃区尺寸"))
	FVector2D DiscardSize = FVector2D(64.f, 64.f);

	// 物品块蓝图（父类必须是 UInventoryItemWidget）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包", meta=(DisplayName="物品控件类"))
	TSubclassOf<UUserWidget> ItemWidgetClass;

	// 由打开背包的一方赋值
	UPROPERTY(BlueprintReadWrite, Category="背包", meta=(DisplayName="背包组件"))
	UInventoryComponent* InventoryComp = nullptr;

	// 物品层 CanvasPanel（蓝图里必须放一个并命名为 ItemCanvas）
	UPROPERTY(meta = (DisplayName="物品画布", BindWidget))
	UCanvasPanel* ItemCanvas = nullptr;

	// 拖拽高亮块（蓝图里放一个 Image 命名为 Highlight，作为 ItemCanvas 的子节点）
	UPROPERTY(meta = (DisplayName="放置高亮", BindWidget))
	UImage* Highlight = nullptr;

	// 重建所有物品块
	UFUNCTION(BlueprintCallable, Category="背包", meta=(DisplayName="刷新界面"))
	void Refresh();

	// 丢弃发生时的钩子（蓝图实现：生成 AItemPickup 到世界）
	UFUNCTION(BlueprintImplementableEvent, Category="背包", meta=(DisplayName="丢弃物品时"))
	void OnItemDiscarded(UPARAM(DisplayName="丢弃的物品") const FInventoryItem& Item);

protected:
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual void NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

	UInventoryItemWidget* CreateItemWidget(const FInventoryItem& Item, UTexture2D* Icon);
	void PlaceInCanvas(UWidget* Widget, FVector2D Pos, FVector2D Size);
	void ShowHighlight(FVector2D Pos, FVector2D Size, bool bValid);
	void ClearHighlight();

	bool HitTestSlot(const FVector2D& Local, int32& OutSlotIndex) const;
	void HitTestGrid(const FVector2D& Local, int32& OutX, int32& OutY) const;
	bool InDiscard(const FVector2D& Local) const;
};