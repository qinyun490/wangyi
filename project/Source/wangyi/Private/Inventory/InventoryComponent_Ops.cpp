#include "Inventory/InventoryComponent.h"

// ==== 操作 ====

int32 UInventoryComponent::AddItemToGrid(FName ItemID, int32 X, int32 Y, int32 StackCount, bool bRotated)
{
	if (!CanPlaceInGrid(ItemID, bRotated, X, Y))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Grid;
	Item.GridX = X;
	Item.GridY = Y;
	Item.StackCount = StackCount;
	Item.bRotated = bRotated;
	GridItems.Add(Item);

	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemToSlot(FName ItemID, int32 SlotIndex, int32 StackCount)
{
	if (!CanPlaceInSlot(ItemID, false, SlotIndex))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Slot;
	Item.SlotIndex = SlotIndex;
	Item.StackCount = StackCount;
	Slots[SlotIndex].Item = Item;

	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemAuto(FName ItemID, int32 StackCount)
{
	FInventoryItem Probe;
	Probe.ItemID = ItemID;
	Probe.StackCount = StackCount;

	int32 X = 0, Y = 0;
	if (!FindFirstFit(Probe, X, Y))
	{
		Probe.bRotated = true;
		if (!FindFirstFit(Probe, X, Y))
		{
			return INDEX_NONE;
		}
	}
	return AddItemToGrid(ItemID, X, Y, StackCount, Probe.bRotated);
}

bool UInventoryComponent::PlaceItem(int32 UID, int32 X, int32 Y)
{
	// 先把来源从任意容器移除（之后所有判定都不再和它自己冲突）
	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	int32 TargetIndex = FindGridItemAtPoint(X, Y);
	if (TargetIndex == INDEX_NONE)
	{
		// 空位：直接放
		if (TryAddToGrid(Src, X, Y))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	FInventoryItem Tgt = GridItems[TargetIndex];

	// 落在自己身上：无操作
	if (Tgt.UID == Src.UID)
	{
		RestoreItem(Src);
		return true;
	}

	// 同种可堆叠：合并
	if (CanStack(Tgt, Src))
	{
		Tgt.StackCount += Src.StackCount;
		GridItems[TargetIndex] = Tgt;
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 交换：把目标也移除，双向验证（尺寸 + 剩余空间）
	GridItems.RemoveAt(TargetIndex);

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 → 网格：Src 去 Tgt 的格子，Tgt 去 Src 的原槽位
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 ↔ 网格：互换左上角位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 有一边放不下：整体回滚
	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}

bool UInventoryComponent::PlaceItemInSlot(int32 UID, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}

	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	// 尺寸/类型不匹配，直接回滚
	if (!DoesFitSlot(Src.ItemID, Src.bRotated, SlotIndex))
	{
		RestoreItem(Src);
		return false;
	}

	if (Slots[SlotIndex].Item.IsEmpty())
	{
		// 空槽：直接放
		if (TryAddToSlot(Src, SlotIndex))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	// 槽位已被占：交换
	FInventoryItem Tgt = Slots[SlotIndex].Item;
	Slots[SlotIndex].Item = FInventoryItem();

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 ↔ 槽：互换
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 → 槽：Tgt 去 Src 的原网格位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}

bool UInventoryComponent::RotateItem(int32 UID)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx == INDEX_NONE)
	{
		return false;
	}

	FInventoryItem Item = GridItems[GridIdx];
	Item.bRotated = !Item.bRotated;

	GridItems.RemoveAt(GridIdx);
	if (CanPlaceInGrid(Item.ItemID, Item.bRotated, Item.GridX, Item.GridY))
	{
		GridItems.Add(Item);
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 旋转后放不下：回滚
	Item.bRotated = !Item.bRotated;
	GridItems.Add(Item);
	return false;
}

FInventoryItem UInventoryComponent::DropItem(int32 UID)
{
	FInventoryItem Item;
	if (RemoveItemByUID(UID, Item))
	{
		OnInventoryChanged.Broadcast();
		return Item;
	}
	return FInventoryItem();
}

int32 UInventoryComponent::GetRelicValue() const
{
	int64 Value = 0;
	auto Accumulate = [&](const FInventoryItem& Item)
	{
		const FItemDefinition* Definition = GetDefinition(Item.ItemID);
		if (Definition && Definition->Type == EItemType::Relic)
		{
			Value += static_cast<int64>(FMath::Max(0, Definition->ExtractionValue)) * FMath::Max(0, Item.StackCount);
		}
	};
	for (const FInventoryItem& Item : GridItems)
	{
		Accumulate(Item);
	}
	for (const FInventorySlot& Entry : Slots)
	{
		Accumulate(Entry.Item);
	}
	return static_cast<int32>(FMath::Min<int64>(Value, MAX_int32));
}

float UInventoryComponent::GetCarriedWeight() const
{
	float Total = 0.f;
	auto Accumulate = [&](const FInventoryItem& Item)
	{
		if (Item.IsEmpty() || Item.StackCount <= 0)
		{
			return;
		}
		const FItemDefinition* Definition = GetDefinition(Item.ItemID);
		if (Definition)
		{
			Total += FMath::Max(0.f, Definition->Weight) * Item.StackCount;
		}
	};
	for (const FInventoryItem& Item : GridItems)
	{
		Accumulate(Item);
	}
	for (const FInventorySlot& Entry : Slots)
	{
		Accumulate(Entry.Item);
	}
	return Total;
}

void UInventoryComponent::ClearInventory()
{
	GridItems.Empty();
	for (FInventorySlot& Entry : Slots)
	{
		Entry.Item = FInventoryItem();
	}
	OnInventoryChanged.Broadcast();
}
