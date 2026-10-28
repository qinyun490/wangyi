// 系统: B 交互与搜集自动化测试夹具
// 职责: 为背包、拾取和收益快照测试提供一致的内存物品表与最小世界。
// 信号: 无。
// 方法: MakeItemTable / MakeTestWorld 创建隔离测试数据。
// 依赖: FItemDefinition、UDataTable 与 UWorld。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Inventory/ItemTypes.h"

namespace LootTestFixtures
{
inline UDataTable* MakeItemTable()
{
	UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
	Table->RowStruct = FItemDefinition::StaticStruct();

	FItemDefinition Ammo;
	Ammo.ItemID = TEXT("Test_Ammo");
	Ammo.DisplayName = FText::FromString(TEXT("Test Ammo"));
	Ammo.Value = 1;
	Ammo.SizeX = 1;
	Ammo.SizeY = 1;
	Ammo.Type = EItemType::Ammo;
	Ammo.MaxStackSize = 2;
	Ammo.EffectValue = 30;
	Table->AddRow(FName(TEXT("Test_Ammo")), Ammo);

	FItemDefinition Relic;
	Relic.ItemID = TEXT("Test_Relic");
	Relic.DisplayName = FText::FromString(TEXT("Test Relic"));
	Relic.Value = 25;
	Relic.SizeX = 1;
	Relic.SizeY = 1;
	Relic.Type = EItemType::Relic;
	Relic.MaxStackSize = 1;
	Table->AddRow(FName(TEXT("Test_Relic")), Relic);

	FItemDefinition Medical;
	Medical.ItemID = TEXT("Test_Med");
	Medical.DisplayName = FText::FromString(TEXT("Test Med"));
	Medical.Value = 20;
	Medical.SizeX = 1;
	Medical.SizeY = 1;
	Medical.Type = EItemType::Medical;
	Medical.MaxStackSize = 5;
	Medical.EffectValue = 25;
	Table->AddRow(FName(TEXT("Test_Med")), Medical);
	return Table;
}

inline UWorld* MakeTestWorld()
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false)
		.CreateNavigation(false)
		.CreateAISystem(false)
		.ShouldSimulatePhysics(false)
		.SetTransactional(false);
	return UWorld::CreateWorld(
		EWorldType::Game,
		false,
		NAME_None,
		nullptr,
		true,
		ERHIFeatureLevel::Num,
		&Init);
}
}
