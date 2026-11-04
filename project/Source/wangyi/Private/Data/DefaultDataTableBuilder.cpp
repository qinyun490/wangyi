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
	// 9 行物品数据，对应 07 编辑器接线清单 DT_Items
	DefaultItemMap.Emplace(TEXT("Rifle_AK"), FItemDefinition{
		TEXT("Rifle_AK"),
		FText::FromString(TEXT("AK步枪")),
		nullptr,
		3, 3,
		EItemType::Weapon,
		1,
		0
	});

	DefaultItemMap.Emplace(TEXT("SMG"), FItemDefinition{
		TEXT("SMG"),
		FText::FromString(TEXT("冲锋枪")),
		nullptr,
		2, 3,
		EItemType::Weapon,
		1,
		0
	});

	DefaultItemMap.Emplace(TEXT("Relic_Small"), FItemDefinition{
		TEXT("Relic_Small"),
		FText::FromString(TEXT("小型遗物")),
		nullptr,
		1, 1,
		EItemType::Relic,
		1,
		50
	});

	DefaultItemMap.Emplace(TEXT("Relic_Big"), FItemDefinition{
		TEXT("Relic_Big"),
		FText::FromString(TEXT("大型遗物")),
		nullptr,
		2, 2,
		EItemType::Relic,
		1,
		200
	});

	DefaultItemMap.Emplace(TEXT("Ammo_556"), FItemDefinition{
		TEXT("Ammo_556"),
		FText::FromString(TEXT("5.56mm弹药")),
		nullptr,
		1, 1,
		EItemType::Ammo,
		60,
		0
	});

	DefaultItemMap.Emplace(TEXT("Ammo_9mm"), FItemDefinition{
		TEXT("Ammo_9mm"),
		FText::FromString(TEXT("9mm弹药")),
		nullptr,
		1, 2,
		EItemType::Ammo,
		60,
		0
	});

	DefaultItemMap.Emplace(TEXT("Med_Bandage"), FItemDefinition{
		TEXT("Med_Bandage"),
		FText::FromString(TEXT("绷带")),
		nullptr,
		1, 1,
		EItemType::Medical,
		5,
		0
	});

	DefaultItemMap.Emplace(TEXT("Med_Kit"), FItemDefinition{
		TEXT("Med_Kit"),
		FText::FromString(TEXT("急救包")),
		nullptr,
		2, 2,
		EItemType::Medical,
		1,
		0
	});

	DefaultItemMap.Emplace(TEXT("Armor"), FItemDefinition{
		TEXT("Armor"),
		FText::FromString(TEXT("护甲")),
		nullptr,
		2, 2,
		EItemType::Equipment,
		1,
		0
	});
}

UDataTable* UDefaultDataTableBuilder::BuildDefaultItemTable()
{
	if (!DefaultItemTable)
	{
		DefaultItemTable = NewObject<UDataTable>(this, TEXT("DefaultItemTable"));
		DefaultItemTable->RowStruct = FItemDefinition::StaticStruct();

		// 将 TMap 数据写入 DataTable 行
		for (auto& Pair : DefaultItemMap)
		{
			FName RowName = Pair.Key;
			FItemDefinition* Row = DefaultItemTable->FindRow<FItemDefinition>(RowName, TEXT(""));
			if (!Row)
			{
				Row = DefaultItemTable->AddRow<FItemDefinition>(RowName);
			}
			*Row = Pair.Value;
		}
	}
	return DefaultItemTable;
}

const FItemDefinition* UDefaultDataTableBuilder::GetDefaultItemDefinition(FName ItemID) const
{
	if (DefaultItemMap.Contains(ItemID))
	{
		return &DefaultItemMap[ItemID];
	}
	return nullptr;
}
