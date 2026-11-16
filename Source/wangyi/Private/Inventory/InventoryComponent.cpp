#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 默认专用槽位：主武器 3x3、副武器 2x3、护甲 2x2、头盔 2x2
	FInventorySlot Primary;
	Primary.SlotName = TEXT("Primary");
	Primary.AcceptedType = EItemType::Weapon;
	Primary.SizeX = 3;
	Primary.SizeY = 3;

	FInventorySlot Secondary;
	Secondary.SlotName = TEXT("Secondary");
	Secondary.AcceptedType = EItemType::Weapon;
	Secondary.SizeX = 2;
	Secondary.SizeY = 3;

	FInventorySlot Armor;
	Armor.SlotName = TEXT("Armor");
	Armor.AcceptedType = EItemType::Equipment;
	Armor.SizeX = 2;
	Armor.SizeY = 2;

	FInventorySlot Helmet;
	Helmet.SlotName = TEXT("Helmet");
	Helmet.AcceptedType = EItemType::Equipment;
	Helmet.SizeX = 2;
	Helmet.SizeY = 2;

	Slots = { Primary, Secondary, Armor, Helmet };
}

// ==== 查询 ====

const FItemDefinition* UInventoryComponent::GetDefinition(FName ItemID) const
{
	if (ItemTable)
	{
		for (const auto& Pair : ItemTable->GetRowMap())
		{
			const auto* Row = reinterpret_cast<const FItemDefinition*>(Pair.Value);
			if (Row && Row->ItemID == ItemID) return Row;
		}
	}
	static const TArray<FItemDefinition> Gear=[]{
        TArray<FItemDefinition> Entries;
        auto Add=[&](FName ID,const TCHAR* Name,int W,int H,EItemType Type){
            FItemDefinition D;D.ItemID=ID;D.DisplayName=FText::FromString(Name);D.SizeX=W;D.SizeY=H;D.Type=Type;Entries.Add(D);
        };
        Add(TEXT("SurveyBlade"),TEXT("勘探短剑"),1,3,EItemType::Weapon);
        Add(TEXT("StoneVest"),TEXT("石纹护甲"),2,2,EItemType::Equipment);
        Entries.Last().RequiredSlot=TEXT("Armor");Entries.Last().DamageTakenScale=.85f;
        Add(TEXT("SunSigil"),TEXT("日轮徽记"),1,1,EItemType::Relic);Entries.Last().ExtractionValue=20;
        Add(TEXT("AltarCrystal"),TEXT("祭坛晶核"),1,2,EItemType::Relic);Entries.Last().ExtractionValue=55;
        return Entries;
    }();
    for(const auto& D:Gear) if(D.ItemID==ItemID) return &D;
    if (ItemID == TEXT("RuinsShard"))
	{
		static const FItemDefinition Shard = [] {
			FItemDefinition Definition;
			Definition.ItemID = TEXT("RuinsShard");
			Definition.DisplayName = FText::FromString(TEXT("遗迹残片"));
			Definition.Type = EItemType::Relic;
			Definition.MaxStackSize = 10;
			Definition.ExtractionValue = 5;
			return Definition;
		}();
		return &Shard;
	}
	return nullptr;
}

void UInventoryComponent::GetItemSize(FName ItemID, int32& OutSizeX, int32& OutSizeY) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (Def)
	{
		OutSizeX = Def->SizeX;
		OutSizeY = Def->SizeY;
	}
	else
	{
		OutSizeX = 0;
		OutSizeY = 0;
	}
}

EItemType UInventoryComponent::GetItemType(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->Type : EItemType::Other;
}

int32 UInventoryComponent::GetItemMaxStack(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->MaxStackSize : 1;
}

TArray<FInventoryItem> UInventoryComponent::GetGridItems() const
{
	return GridItems;
}

TArray<FInventorySlot> UInventoryComponent::GetSlots() const
{
	return Slots;
}

bool UInventoryComponent::FindItem(int32 UID, FInventoryItem& OutItem) const
{
	for (const FInventoryItem& It : GridItems)
	{
		if (It.UID == UID)
		{
			OutItem = It;
			return true;
		}
	}
	for (const FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			return true;
		}
	}
	return false;
}

// ==== 内部工具 ====

void UInventoryComponent::GetEffectiveSize(const FInventoryItem& Item, int32& OutW, int32& OutH) const
{
	const FItemDefinition* Def = GetDefinition(Item.ItemID);
	if (!Def)
	{
		OutW = 0;
		OutH = 0;
		return;
	}
	OutW = Item.bRotated ? Def->SizeY : Def->SizeX;
	OutH = Item.bRotated ? Def->SizeX : Def->SizeY;
}

bool UInventoryComponent::RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const
{
	return !(X1 + W1 <= X2 || X2 + W2 <= X1 || Y1 + H1 <= Y2 || Y2 + H2 <= Y1);
}

int32 UInventoryComponent::FindGridItemIndex(int32 UID) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		if (GridItems[i].UID == UID)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 UInventoryComponent::FindGridItemAtPoint(int32 X, int32 Y) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		int32 W = 0, H = 0;
		GetEffectiveSize(GridItems[i], W, H);
		if (X >= GridItems[i].GridX && X < GridItems[i].GridX + W &&
			Y >= GridItems[i].GridY && Y < GridItems[i].GridY + H)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool UInventoryComponent::CanStack(const FInventoryItem& A, const FInventoryItem& B) const
{
	if (A.ItemID != B.ItemID)
	{
		return false;
	}
	const FItemDefinition* Def = GetDefinition(A.ItemID);
	if (!Def || Def->MaxStackSize <= 1)
	{
		return false;
	}
	return A.StackCount + B.StackCount <= Def->MaxStackSize;
}

bool UInventoryComponent::FindFirstFit(const FInventoryItem& Item, int32& OutX, int32& OutY) const
{
	int32 W = 0, H = 0;
	GetEffectiveSize(Item, W, H);
	for (int32 Y = 0; Y + H <= GridHeight; ++Y)
	{
		for (int32 X = 0; X + W <= GridWidth; ++X)
		{
			if (CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
			{
				OutX = X;
				OutY = Y;
				return true;
			}
		}
	}
	return false;
}

// ==== 移除 / 加入 / 恢复（内部，不做校验广播） ====

bool UInventoryComponent::RemoveItemByUID(int32 UID, FInventoryItem& OutItem)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx != INDEX_NONE)
	{
		OutItem = GridItems[GridIdx];
		GridItems.RemoveAt(GridIdx); // 保序移除，保证后续索引稳定
		return true;
	}

	for (FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			Slot.Item = FInventoryItem();
			return true;
		}
	}
	return false;
}

bool UInventoryComponent::TryAddToGrid(const FInventoryItem& Item, int32 X, int32 Y)
{
	if (!CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Grid;
	Copy.GridX = X;
	Copy.GridY = Y;
	Copy.SlotIndex = INDEX_NONE;
	GridItems.Add(Copy);
	return true;
}

bool UInventoryComponent::TryAddToSlot(const FInventoryItem& Item, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	if (!DoesFitSlot(Item.ItemID, Item.bRotated, SlotIndex))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Slot;
	Copy.SlotIndex = SlotIndex;
	Copy.GridX = 0;
	Copy.GridY = 0;
	Slots[SlotIndex].Item = Copy;
	return true;
}

void UInventoryComponent::RestoreItem(const FInventoryItem& Item)
{
	if (Item.Container == EContainerType::Slot)
	{
		if (Slots.IsValidIndex(Item.SlotIndex))
		{
			Slots[Item.SlotIndex].Item = Item;
		}
	}
	else
	{
		GridItems.Add(Item);
	}
}

// ==== 放置判定 ====

bool UInventoryComponent::CanPlaceInGrid(FName ItemID, bool bRotated, int32 X, int32 Y) const
{
	return FitsGrid(ItemID,bRotated,X,Y,INDEX_NONE);
}

bool UInventoryComponent::FitsGrid(FName ItemID,bool bRotated,int32 X,int32 Y,int32 IgnoreUID) const
{
    const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;

	// 边界检查
	if (W <= 0 || H <= 0 || X < 0 || Y < 0 || X > GridWidth-W || Y > GridHeight-H)
	{
		return false;
	}

	// 重叠检查：与每个已放物品的矩形比对
	for (const FInventoryItem& Other : GridItems)
	{
		if(Other.UID==IgnoreUID) continue;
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
	return W > 0 && H > 0 && W <= Slot.SizeX && H <= Slot.SizeY && Def->Type == Slot.AcceptedType && (Def->RequiredSlot.IsNone() || Def->RequiredSlot==Slot.SlotName);
}

bool UInventoryComponent::CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	return DoesFitSlot(ItemID, bRotated, SlotIndex);
}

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
        Probe.bRotated=true;
        if (!FindFirstFit(Probe,X,Y)) return INDEX_NONE;
    }
    return AddItemToGrid(ItemID,X,Y,StackCount,Probe.bRotated);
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
 int64 Value=0;
 auto Accumulate=[&](const FInventoryItem& Item)
 {
  const FItemDefinition* Definition=GetDefinition(Item.ItemID);
  if (Definition && Definition->Type==EItemType::Relic) Value+=static_cast<int64>(FMath::Max(0,Definition->ExtractionValue))*FMath::Max(0,Item.StackCount);
 };
 for (const FInventoryItem& Item: GridItems) Accumulate(Item);
 for (const FInventorySlot& Entry: Slots) Accumulate(Entry.Item);
 return static_cast<int32>(FMath::Min<int64>(Value,MAX_int32));
}
void UInventoryComponent::ClearInventory()
{
 GridItems.Empty();
 for (FInventorySlot& Entry: Slots) Entry.Item=FInventoryItem();
 OnInventoryChanged.Broadcast();
}

