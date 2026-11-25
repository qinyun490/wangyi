#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

// ==== 放置判定 ====
// 注意：CanPlaceInGrid 与它的算法 FitsGrid 都放在 InventoryComponent.cpp 里。
// 2026-11-24 并入 main 时发现两边各写了一套放置判定（develop 这份内联、main 那份委托 FitsGrid），
// 只保留一处以免出现同名重复定义（链接期会炸；规范 §4.9「同一功能不许各系统各抄一份」）。
// 保留 main 那份的原因是：main 新增的 GridTransfer.cpp 依赖 FitsGrid，且它多一个 IgnoreUID 参数。
// 本文件只管"槽位"侧的两个判定。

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
	// 尺寸必须与槽位完全一致（develop 的口径：装备槽是按型定死的）。
	// RequiredSlot 是 2026-11-24 自 main 并入的新能力：数据里指定了"必须进哪个槽"时才校验槽名。
	// 注意没照搬 main 的 `W <= Slot.SizeX`——那会放宽成"塞得下就进"，小件就能钻进武器槽。
	return W == Slot.SizeX && H == Slot.SizeY && Def->Type == Slot.AcceptedType
		&& (Def->RequiredSlot.IsNone() || Def->RequiredSlot == Slot.SlotName);
}

bool UInventoryComponent::CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	return DoesFitSlot(ItemID, bRotated, SlotIndex);
}
