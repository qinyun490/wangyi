#include "Inventory/InventoryComponent.h"

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Items/ItemPickup.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	DroppedItemClass = AItemPickup::StaticClass();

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
	if (!ItemTable)
	{
		return nullptr;
	}
	// 遍历 DataTable，按 ItemID 字段匹配（比按行名 FindRow 更不容易出错）
	for (const auto& Pair : ItemTable->GetRowMap())
	{
		const FItemDefinition* Row = reinterpret_cast<const FItemDefinition*>(Pair.Value);
		if (Row && Row->ItemID == ItemID)
		{
			return Row;
		}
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

int32 UInventoryComponent::GetTotalItemQuantity(FName ItemID) const
{
	int32 Total = 0;
	for (const FInventoryItem& Item : GridItems)
	{
		if (Item.ItemID == ItemID)
		{
			Total += Item.StackCount;
		}
	}
	for (const FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.ItemID == ItemID)
		{
			Total += Slot.Item.StackCount;
		}
	}
	return Total;
}

int32 UInventoryComponent::GetRelicValue() const
{
	int32 TotalValue = 0;
	auto AddValue = [this, &TotalValue](const FInventoryItem& Item)
	{
		if (Item.IsEmpty())
		{
			return;
		}
		const FItemDefinition* Definition = GetDefinition(Item.ItemID);
		if (Definition && Definition->Type == EItemType::Relic)
		{
			TotalValue += Definition->Value * Item.StackCount;
		}
	};
	for (const FInventoryItem& Item : GridItems)
	{
		AddValue(Item);
	}
	for (const FInventorySlot& Slot : Slots)
	{
		AddValue(Slot.Item);
	}
	return TotalValue;
}

bool UInventoryComponent::CanAddItemQuantity(FName ItemID, int32 Quantity) const
{
	FItemGrant Grant;
	Grant.ItemID = ItemID;
	Grant.Quantity = Quantity;
	TArray<FItemGrant> Grants;
	Grants.Add(Grant);
	return CanAddItems(Grants);
}

bool UInventoryComponent::CanAddItems(const TArray<FItemGrant>& Grants) const
{
	if (Grants.IsEmpty())
	{
		return false;
	}

	// 在副本上依序模拟全部赠予。副本包含每一格占用和每一堆剩余容量。
	TArray<FInventoryItem> Simulated = GridItems;
	for (const FItemGrant& Grant : Grants)
	{
		const FItemDefinition* Definition = GetDefinition(Grant.ItemID);
		if (!Definition || Grant.Quantity <= 0 ||
			Definition->SizeX <= 0 || Definition->SizeY <= 0)
		{
			return false;
		}

		const int32 MaxStack = FMath::Max(1, Definition->MaxStackSize);
		int32 Remaining = Grant.Quantity;

		// 先填未满的同类堆叠，不额外占格。
		for (FInventoryItem& Existing : Simulated)
		{
			if (Existing.ItemID != Grant.ItemID || Existing.StackCount >= MaxStack)
			{
				continue;
			}
			const int32 Added = FMath::Min(MaxStack - Existing.StackCount, Remaining);
			Existing.StackCount += Added;
			Remaining -= Added;
			if (Remaining == 0)
			{
				break;
			}
		}

		while (Remaining > 0)
		{
			bool bFound = false;
			for (int32 Y = 0; Y + Definition->SizeY <= GridHeight && !bFound; ++Y)
			{
				for (int32 X = 0; X + Definition->SizeX <= GridWidth; ++X)
				{
					const FIntRect Candidate(
						X, Y,
						X + Definition->SizeX, Y + Definition->SizeY);
					const bool bOverlaps = Simulated.ContainsByPredicate(
						[this, &Candidate](const FInventoryItem& Existing)
						{
							int32 Width = 0;
							int32 Height = 0;
							GetEffectiveSize(Existing, Width, Height);
							const FIntRect ExistingRect(
								Existing.GridX, Existing.GridY,
								Existing.GridX + Width, Existing.GridY + Height);
							return Candidate.Intersect(ExistingRect);
						});

					if (!bOverlaps)
					{
						FInventoryItem NewItem;
						NewItem.ItemID = Grant.ItemID;
						NewItem.Container = EContainerType::Grid;
						NewItem.GridX = X;
						NewItem.GridY = Y;
						NewItem.StackCount = FMath::Min(MaxStack, Remaining);
						Simulated.Add(NewItem);
						Remaining -= NewItem.StackCount;
						bFound = true;
						break;
					}
				}
			}

			if (!bFound)
			{
				return false;
			}
		}
	}
	return true;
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

// ==== 操作 ====

int32 UInventoryComponent::AddItemToGrid(FName ItemID, int32 X, int32 Y, int32 StackCount, bool bRotated)
{
	const FItemDefinition* Definition = GetDefinition(ItemID);
	if (!Definition || StackCount <= 0 || StackCount > FMath::Max(1, Definition->MaxStackSize))
	{
		return -1;
	}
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

	OnItemQuantityChanged.Broadcast(ItemID, StackCount);
	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemToSlot(FName ItemID, int32 SlotIndex, int32 StackCount)
{
	const FItemDefinition* Definition = GetDefinition(ItemID);
	if (!Definition || StackCount <= 0 || StackCount > FMath::Max(1, Definition->MaxStackSize))
	{
		return -1;
	}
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

	OnItemQuantityChanged.Broadcast(ItemID, StackCount);
	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemAuto(FName ItemID, int32 StackCount)
{
	// 先做全量预检，避免拾取/开箱只加入一部分。
	if (!CanAddItemQuantity(ItemID, StackCount))
	{
		return -1;
	}

	const FItemDefinition* Definition = GetDefinition(ItemID);
	const int32 MaxStack = FMath::Max(1, Definition->MaxStackSize);
	const TArray<FInventoryItem> OriginalGrid = GridItems;
	const int32 OriginalNextUID = NextUID;
	int32 Remaining = StackCount;
	int32 FirstAffectedUID = -1;

	// 先合并所有未满的已有堆叠。
	for (FInventoryItem& Existing : GridItems)
	{
		if (Existing.ItemID != ItemID || Existing.StackCount >= MaxStack)
		{
			continue;
		}

		const int32 Added = FMath::Min(MaxStack - Existing.StackCount, Remaining);
		if (Added <= 0)
		{
			continue;
		}
		Existing.StackCount += Added;
		Remaining -= Added;
		if (FirstAffectedUID == -1)
		{
			FirstAffectedUID = Existing.UID;
		}
		if (Remaining == 0)
		{
			break;
		}
	}

	// 剩余数量按最大堆叠拆分成新实例。
	while (Remaining > 0)
	{
		FInventoryItem Probe;
		Probe.ItemID = ItemID;
		int32 X = 0;
		int32 Y = 0;
		if (!FindFirstFit(Probe, X, Y))
		{
			// CanAddItemQuantity 已保证不会到这里；仍回滚以防运行时数据被外部修改。
			GridItems = OriginalGrid;
			NextUID = OriginalNextUID;
			return -1;
		}

		FInventoryItem NewItem;
		NewItem.UID = NextUID++;
		NewItem.ItemID = ItemID;
		NewItem.Container = EContainerType::Grid;
		NewItem.GridX = X;
		NewItem.GridY = Y;
		NewItem.StackCount = FMath::Min(MaxStack, Remaining);
		GridItems.Add(NewItem);
		Remaining -= NewItem.StackCount;
		if (FirstAffectedUID == -1)
		{
			FirstAffectedUID = NewItem.UID;
		}
	}

	OnItemQuantityChanged.Broadcast(ItemID, StackCount);
	OnInventoryChanged.Broadcast();
	return FirstAffectedUID;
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
		OnItemQuantityChanged.Broadcast(Tgt.ItemID, Src.StackCount);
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
		OnItemQuantityChanged.Broadcast(Item.ItemID, -Item.StackCount);
		OnInventoryChanged.Broadcast();
		return Item;
	}
	return FInventoryItem();
}

void UInventoryComponent::ClearInventory()
{
	for (const FInventoryItem& Item : GridItems)
	{
		OnItemQuantityChanged.Broadcast(Item.ItemID, -Item.StackCount);
	}
	for (const FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty())
		{
			OnItemQuantityChanged.Broadcast(Slot.Item.ItemID, -Slot.Item.StackCount);
		}
	}

	GridItems.Empty();
	for (FInventorySlot& Slot : Slots)
	{
		Slot.Item = FInventoryItem();
	}
	OnInventoryChanged.Broadcast();
}

AItemPickup* UInventoryComponent::DropItemToWorld(int32 UID, AActor* User)
{
	FInventoryItem Item;
	if (!IsValid(User) || !FindItem(UID, Item) || !DroppedItemClass)
	{
		return nullptr;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector DropLocation =
		User->GetActorLocation() +
		User->GetActorForwardVector() * DropDistance +
		FVector(0.f, 0.f, DropHeight);
	const FTransform DropTransform(User->GetActorRotation(), DropLocation);
	AItemPickup* Pickup = World->SpawnActorDeferred<AItemPickup>(
		DroppedItemClass,
		DropTransform,
		User,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pickup)
	{
		return nullptr;
	}

	// 丢弃物必须由玩家再次按 E 决定是否拾取，避免刚丢下就被自动吸回。
	Pickup->ItemID = Item.ItemID;
	Pickup->StackCount = Item.StackCount;
	Pickup->bAutoPickupOnOverlap = false;
	Pickup->bDestroyAfterPickup = true;
	Pickup->PickupPrompt = FText::FromString(TEXT("按 E 拾取丢弃物"));
	Pickup->InventoryFullPrompt = FText::FromString(TEXT("背包空间不足"));
	Pickup->CollectedPrompt = FText::FromString(TEXT("物品已拾取"));
	Pickup->FinishSpawning(DropTransform);

	if (DropItem(UID).IsEmpty())
	{
		Pickup->Destroy();
		return nullptr;
	}
	return Pickup;
}

bool UInventoryComponent::UseItem(int32 UID, int32 Quantity)
{
	FInventoryItem Item;
	if (Quantity <= 0 || !FindItem(UID, Item) || Item.StackCount < Quantity)
	{
		return false;
	}

	const FItemDefinition* Definition = GetDefinition(Item.ItemID);
	if (!Definition ||
		(Definition->Type != EItemType::Medical && Definition->Type != EItemType::Ammo))
	{
		return false;
	}

	const int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx != INDEX_NONE)
	{
		if (GridItems[GridIdx].StackCount == Quantity)
		{
			GridItems.RemoveAt(GridIdx);
		}
		else
		{
			GridItems[GridIdx].StackCount -= Quantity;
		}
	}
	else
	{
		bool bConsumedFromSlot = false;
		for (FInventorySlot& Slot : Slots)
		{
			if (Slot.Item.IsEmpty() || Slot.Item.UID != UID)
			{
				continue;
			}

			if (Slot.Item.StackCount == Quantity)
			{
				Slot.Item = FInventoryItem();
			}
			else
			{
				Slot.Item.StackCount -= Quantity;
			}
			bConsumedFromSlot = true;
			break;
		}
		if (!bConsumedFromSlot)
		{
			return false;
		}
	}

	LastItemUsed.ItemID = Item.ItemID;
	LastItemUsed.ItemType = Definition->Type;
	LastItemUsed.Quantity = Quantity;
	LastItemUsed.EffectValue = Definition->EffectValue;
	OnItemQuantityChanged.Broadcast(Item.ItemID, -Quantity);
	OnItemUsed.Broadcast(LastItemUsed);
	OnInventoryChanged.Broadcast();
	return true;
}
