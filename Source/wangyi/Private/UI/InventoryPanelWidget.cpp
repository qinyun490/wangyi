#include "UI/InventoryPanelWidget.h"

#include "UI/InventoryItemWidget.h"
#include "UI/ItemDragDropOperation.h"
#include "Inventory/InventoryComponent.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SlateWrapperTypes.h"
#include "Input/Events.h"
#include "Layout/Geometry.h"

void UInventoryPanelWidget::Refresh()
{
	if (!ItemCanvas || !InventoryComp)
	{
		return;
	}
	ItemCanvas->ClearChildren();

	// 网格物品
	for (const FInventoryItem& It : InventoryComp->GetGridItems())
	{
		int32 SizeX = 0, SizeY = 0;
		InventoryComp->GetItemSize(It.ItemID, SizeX, SizeY);
		if (It.bRotated)
		{
			int32 T = SizeX;
			SizeX = SizeY;
			SizeY = T;
		}

		const FItemDefinition* Def = InventoryComp->GetDefinition(It.ItemID);
		UInventoryItemWidget* W = CreateItemWidget(It, Def ? Def->Icon : nullptr);
		if (!W)
		{
			continue;
		}

		const FVector2D Pos(GridOrigin.X + It.GridX * CellSize, GridOrigin.Y + It.GridY * CellSize);
		const FVector2D Size(SizeX * CellSize, SizeY * CellSize);
		PlaceInCanvas(W, Pos, Size);
	}

	// 槽位物品
	const TArray<FInventorySlot> SlotList = InventoryComp->GetSlots();
	for (int32 i = 0; i < SlotList.Num(); ++i)
	{
		if (SlotList[i].Item.IsEmpty() || !SlotPositions.IsValidIndex(i))
		{
			continue;
		}
		const FItemDefinition* Def = InventoryComp->GetDefinition(SlotList[i].Item.ItemID);
		UInventoryItemWidget* W = CreateItemWidget(SlotList[i].Item, Def ? Def->Icon : nullptr);
		if (!W)
		{
			continue;
		}
		PlaceInCanvas(W, SlotPositions[i], FVector2D(SlotList[i].SizeX * CellSize, SlotList[i].SizeY * CellSize));
	}

	ClearHighlight();
}

UInventoryItemWidget* UInventoryPanelWidget::CreateItemWidget(const FInventoryItem& Item, UTexture2D* Icon)
{
	if (!ItemWidgetClass)
	{
		return nullptr;
	}
	UInventoryItemWidget* W = CreateWidget<UInventoryItemWidget>(GetOwningPlayer(), ItemWidgetClass);
	if (!W)
	{
		return nullptr;
	}
	W->SetData(Item, Icon);
	return W;
}

void UInventoryPanelWidget::PlaceInCanvas(UWidget* Widget, FVector2D Pos, FVector2D Size)
{
	if (!Widget || !ItemCanvas)
	{
		return;
	}
	ItemCanvas->AddChild(Widget);
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
	{
		CanvasSlot->SetAutoSize(false);
		CanvasSlot->SetPosition(Pos);
		CanvasSlot->SetSize(Size);
	}
}

// ==== 拖拽落点 ====

bool UInventoryPanelWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	UItemDragDropOperation* Op = Cast<UItemDragDropOperation>(InOperation);
	if (!Op || !InventoryComp)
	{
		return false;
	}

	// 用面板自身几何，屏幕坐标 → 面板局部坐标
	const FVector2D Local = GetCachedGeometry().AbsoluteToLocal(InDragDropEvent.GetScreenSpacePosition());

	// 丢弃区
	if (InDiscard(Local))
	{
		FInventoryItem Dropped;
		InventoryComp->FindItem(Op->ItemUID, Dropped);
		if (!Dropped.IsEmpty() &&
			InventoryComp->DropItemToWorld(Op->ItemUID, GetOwningPlayerPawn()))
		{
			OnItemDiscarded(Dropped);
		}
		Refresh();
		return true;
	}

	// 专用槽位
	int32 SlotIndex = -1;
	if (HitTestSlot(Local, SlotIndex))
	{
		const bool bOK = InventoryComp->PlaceItemInSlot(Op->ItemUID, SlotIndex);
		Refresh();
		return bOK;
	}

	// 主网格
	int32 GX = 0, GY = 0;
	HitTestGrid(Local, GX, GY);
	const bool bOK = InventoryComp->PlaceItem(Op->ItemUID, GX, GY);
	Refresh();
	return bOK;
}

bool UInventoryPanelWidget::NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	UItemDragDropOperation* Op = Cast<UItemDragDropOperation>(InOperation);
	if (!Op || !InventoryComp || !Highlight)
	{
		return false;
	}

	FInventoryItem Item;
	if (!InventoryComp->FindItem(Op->ItemUID, Item))
	{
		return false;
	}
	int32 SizeX = 0, SizeY = 0;
	InventoryComp->GetItemSize(Item.ItemID, SizeX, SizeY);
	if (Item.bRotated)
	{
		int32 T = SizeX;
		SizeX = SizeY;
		SizeY = T;
	}

	const FVector2D Local = GetCachedGeometry().AbsoluteToLocal(InDragDropEvent.GetScreenSpacePosition());

	int32 SlotIndex = -1;
	if (HitTestSlot(Local, SlotIndex))
	{
		const TArray<FInventorySlot> SlotList = InventoryComp->GetSlots();
		if (SlotList.IsValidIndex(SlotIndex) && SlotPositions.IsValidIndex(SlotIndex))
		{
			const FVector2D Size(SlotList[SlotIndex].SizeX * CellSize, SlotList[SlotIndex].SizeY * CellSize);
			const bool bValid = InventoryComp->CanPlaceInSlot(Item.ItemID, Item.bRotated, SlotIndex);
			ShowHighlight(SlotPositions[SlotIndex], Size, bValid);
			return true;
		}
		return false;
	}

	int32 GX = 0, GY = 0;
	HitTestGrid(Local, GX, GY);
	const FVector2D Pos(GridOrigin.X + GX * CellSize, GridOrigin.Y + GY * CellSize);
	const FVector2D Size(SizeX * CellSize, SizeY * CellSize);
	const bool bValid = InventoryComp->CanPlaceInGrid(Item.ItemID, Item.bRotated, GX, GY);
	ShowHighlight(Pos, Size, bValid);
	return true;
}

void UInventoryPanelWidget::NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	ClearHighlight();
}

// ==== 命中检测 ====

bool UInventoryPanelWidget::HitTestSlot(const FVector2D& Local, int32& OutSlotIndex) const
{
	if (!InventoryComp)
	{
		return false;
	}
	const TArray<FInventorySlot> SlotList = InventoryComp->GetSlots();
	const int32 N = FMath::Min(SlotPositions.Num(), SlotList.Num());
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D Origin = SlotPositions[i];
		const FVector2D Size(SlotList[i].SizeX * CellSize, SlotList[i].SizeY * CellSize);
		if (Local.X >= Origin.X && Local.X <= Origin.X + Size.X &&
			Local.Y >= Origin.Y && Local.Y <= Origin.Y + Size.Y)
		{
			OutSlotIndex = i;
			return true;
		}
	}
	return false;
}

void UInventoryPanelWidget::HitTestGrid(const FVector2D& Local, int32& OutX, int32& OutY) const
{
	OutX = FMath::FloorToInt((Local.X - GridOrigin.X) / CellSize);
	OutY = FMath::FloorToInt((Local.Y - GridOrigin.Y) / CellSize);
}

bool UInventoryPanelWidget::InDiscard(const FVector2D& Local) const
{
	return Local.X >= DiscardOrigin.X && Local.X <= DiscardOrigin.X + DiscardSize.X &&
		Local.Y >= DiscardOrigin.Y && Local.Y <= DiscardOrigin.Y + DiscardSize.Y;
}

// ==== 高亮 ====

void UInventoryPanelWidget::ShowHighlight(FVector2D Pos, FVector2D Size, bool bValid)
{
	if (!Highlight)
	{
		return;
	}
	Highlight->SetVisibility(ESlateVisibility::Visible);
	Highlight->SetColorAndOpacity(bValid ? FLinearColor(0.f, 1.f, 0.f, 0.4f) : FLinearColor(1.f, 0.f, 0.f, 0.4f));
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Highlight->Slot))
	{
		CanvasSlot->SetPosition(Pos);
		CanvasSlot->SetSize(Size);
	}
}

void UInventoryPanelWidget::ClearHighlight()
{
	if (Highlight)
	{
		Highlight->SetVisibility(ESlateVisibility::Hidden);
	}
}
