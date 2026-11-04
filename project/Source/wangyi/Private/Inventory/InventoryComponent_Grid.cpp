#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

// ==== 放置判定 ====

bool UInventoryComponent::CanPlaceInGrid(FName ItemID, bool bRotated, int32 X, int32 Y) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;

	// 边界检查
	if (X < 0 || Y < 0 || X + W > GridWidth || Y + H > GridHeight)
	{
		return false;
	}

	// 重叠检查：与每个已放物品的矩形比对
	for (const FInventoryItem& Other : GridItems)
	{
		int32 OW = 0, OH = 0;
		GetEffectiveSize(Other, OW, OH);
		if (RectOverlap(X, Y, W, H, Other.GridX, Other.GridY, OW, OH))
		{
			return false;
		}
	}
	return true;
}

bool UInventoryComponent::DoesFitSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	const FInventorySlot& Slot = Slots[SlotIndex];
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;
	return W == Slot.SizeX && H == Slot.SizeY && Def->Type == Slot.AcceptedType;
}

bool UInventoryComponent::CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	return DoesFitSlot(ItemID, bRotated, SlotIndex);
}
