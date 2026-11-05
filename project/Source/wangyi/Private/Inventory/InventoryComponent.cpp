#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"
#include "Systems/MJGameConfigData.h"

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

	// 加载配置数据
	if (GameConfigData)
	{
		GridWidth = GameConfigData->GridWidth;
		GridHeight = GameConfigData->GridHeight;
	}
}

// ==== 查询 ====

const FItemDefinition* UInventoryComponent::GetDefinition(FName ItemID) const
{
	if (!ItemTable)
	{
		EnsureDefaultItemTable();
		if (!ItemTable)
		{
			return nullptr;
		}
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

void UInventoryComponent::EnsureDefaultItemTable() const
{
	if (ItemTable)
	{
		return;
	}

	ItemTable = NewObject<UDataTable>(const_cast<UInventoryComponent*>(this), TEXT("DefaultItemTable"));
	if (!ItemTable)
	{
		return;
	}

	ItemTable->RowStruct = FItemDefinition::StaticStruct();

	auto AddRow = [&](FName InItemID, FText InDisplayName, int32 InSizeX, int32 InSizeY, EItemType InType, int32 InMaxStack, int32 InExtractionValue)
	{
		FItemDefinition Row;
		Row.ItemID = InItemID;
		Row.DisplayName = InDisplayName;
		Row.SizeX = InSizeX;
		Row.SizeY = InSizeY;
		Row.Type = InType;
		Row.MaxStackSize = InMaxStack;
		Row.ExtractionValue = InExtractionValue;
		ItemTable->AddRow(InItemID, Row);
	};

	AddRow(TEXT("Rifle_AK"), NSLOCTEXT("Items", "Rifle_AK", "AK步枪"), 3, 3, EItemType::Weapon, 1, 0);
	AddRow(TEXT("SMG"), NSLOCTEXT("Items", "SMG", "冲锋枪"), 2, 3, EItemType::Weapon, 1, 0);
	AddRow(TEXT("Relic_Small"), NSLOCTEXT("Items", "Relic_Small", "小型遗物"), 1, 1, EItemType::Relic, 1, 50);
	AddRow(TEXT("Relic_Big"), NSLOCTEXT("Items", "Relic_Big", "大型遗物"), 2, 2, EItemType::Relic, 1, 200);
	AddRow(TEXT("Ammo_556"), NSLOCTEXT("Items", "Ammo_556", "5.56mm弹药"), 1, 1, EItemType::Ammo, 60, 0);
	AddRow(TEXT("Ammo_9mm"), NSLOCTEXT("Items", "Ammo_9mm", "9mm弹药"), 1, 2, EItemType::Ammo, 60, 0);
	AddRow(TEXT("Med_Bandage"), NSLOCTEXT("Items", "Med_Bandage", "绷带"), 1, 1, EItemType::Medical, 5, 0);
	AddRow(TEXT("Med_Kit"), NSLOCTEXT("Items", "Med_Kit", "医疗包"), 2, 2, EItemType::Medical, 1, 0);
	AddRow(TEXT("Armor"), NSLOCTEXT("Items", "Armor", "护甲"), 2, 2, EItemType::Equipment, 1, 0);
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


