#include "UI/InventoryItemWidget.h"

#include "UI/ItemDragDropOperation.h"
#include "Blueprint/DragDropOperation.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Input/Reply.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"

void UInventoryItemWidget::SetData(const FInventoryItem& InItem, UTexture2D* InIcon)
{
	ItemData = InItem;
	Icon = InIcon;
	OnDataUpdated();
}

FReply UInventoryItemWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		// 触发拖拽检测，之后会回调 NativeOnDragDetected
		return UWidgetBlueprintLibrary::DetectDragIfPressed(InMouseEvent, this, EKeys::LeftMouseButton).NativeReply;
	}
	return FReply::Unhandled();
}

void UInventoryItemWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation)
{
	UItemDragDropOperation* Op = NewObject<UItemDragDropOperation>();
	Op->ItemUID = ItemData.UID;
	Op->DefaultDragVisual = this;
	Op->Pivot = EDragPivot::MouseDown;
	OutOperation = Op;
}
