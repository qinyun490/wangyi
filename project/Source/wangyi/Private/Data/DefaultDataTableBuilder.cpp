// 系统：数据 / 职责：在运行期构建默认物品数据表，避免编辑器手动创建 .uasset / 信号：无 / 方法：BuildDefaultItemTable, GetDefaultItemDefinition / 依赖：UDataTable, FItemDefinition
// 挂载场景：MJGameInstance 初始化时调用

#include "Data/DefaultDataTableBuilder.h"
#include "Engine/DataTable.h"

UDefaultDataTableBuilder::UDefaultDataTableBuilder()
{
	InitializeDefaultItems();
}

void UDefaultDataTableBuilder::InitializeDefaultItems()
{
	// FItemDefinition 带 GENERATED_BODY，不是聚合类型，不能用花括号初始化列表，
	// 因此逐字段赋值后再入表。
	auto AddDefault = [this](FName InItemID, const FString& InDisplayName, int32 InSizeX, int32 InSizeY,
		EItemType InType, int32 InMaxStack, int32 InExtractionValue)
	{
		FItemDefinition Row;
		Row.ItemID = InItemID;
		Row.DisplayName = FText::FromString(InDisplayName);
		Row.Icon = nullptr;
		Row.SizeX = InSizeX;
		Row.SizeY = InSizeY;
		Row.Type = InType;
		Row.MaxStackSize = InMaxStack;
		Row.ExtractionValue = InExtractionValue;
		DefaultItemMap.Emplace(InItemID, Row);
	};

	// 9 行物品数据，对应 07 编辑器接线清单 DT_Items
	AddDefault(TEXT("Rifle_AK"),    TEXT("AK步枪"),     3, 3, EItemType::Weapon,    1,  0);
	AddDefault(TEXT("SMG"),         TEXT("冲锋枪"),     2, 3, EItemType::Weapon,    1,  0);
	AddDefault(TEXT("Relic_Small"), TEXT("小型遗物"),   1, 1, EItemType::Relic,     1,  50);
	AddDefault(TEXT("Relic_Big"),   TEXT("大型遗物"),   2, 2, EItemType::Relic,     1,  200);
	AddDefault(TEXT("Ammo_556"),    TEXT("5.56mm弹药"), 1, 1, EItemType::Ammo,      60, 0);
	AddDefault(TEXT("Ammo_9mm"),    TEXT("9mm弹药"),    1, 2, EItemType::Ammo,      60, 0);
	AddDefault(TEXT("Med_Bandage"), TEXT("绷带"),       1, 1, EItemType::Medical,   5,  0);
	AddDefault(TEXT("Med_Kit"),     TEXT("急救包"),     2, 2, EItemType::Medical,   1,  0);
	AddDefault(TEXT("Armor"),       TEXT("护甲"),       2, 2, EItemType::Equipment, 1,  0);
}

UDataTable* UDefaultDataTableBuilder::BuildDefaultItemTable()
{
	if (!DefaultItemTable)
	{
		DefaultItemTable = NewObject<UDataTable>(this, TEXT("DefaultItemTable"));
		DefaultItemTable->RowStruct = FItemDefinition::StaticStruct();

		// UDataTable::AddRow 只有 (FName, const FTableRowBase&) 这个非模板重载，
		// 直接整行写入即可，不需要先 FindRow 建空行。
		for (const TPair<FName, FItemDefinition>& Pair : DefaultItemMap)
		{
			DefaultItemTable->AddRow(Pair.Key, Pair.Value);
		}
	}
	return DefaultItemTable;
}

const FItemDefinition* UDefaultDataTableBuilder::GetDefaultItemDefinition(FName ItemID) const
{
	if (const FItemDefinition* Found = DefaultItemMap.Find(ItemID))
	{
		return Found;
	}
	return nullptr;
}
