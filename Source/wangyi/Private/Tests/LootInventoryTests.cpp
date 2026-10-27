// 系统: B 交互与背包自动化测试
// 职责: 验证批量拾取容量、堆叠拆分与普通宝箱单次领取。
// 信号: 通过组件公开状态和结果验证。
// 方法: 运行 Wangyi.Inventory 与 Wangyi.Interaction 自动化用例。
// 依赖: UInventoryComponent、ALootChest 与测试夹具。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Interaction/InteractableInterface.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ChestData.h"
#include "Items/LootChest.h"
#include "MyCharacter.h"
#include "Tests/LootTestFixtures.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInventoryBulkAddTest,
	"Wangyi.Inventory.BulkAddAndCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventoryBulkAddTest::RunTest(const FString& Parameters)
{
	UInventoryComponent* Inventory = NewObject<UInventoryComponent>();
	Inventory->ItemTable = LootTestFixtures::MakeItemTable();
	Inventory->GridWidth = 1;
	Inventory->GridHeight = 2;

	TestEqual(
		TEXT("A batch that does not fit is rejected atomically"),
		Inventory->AddItemAuto(TEXT("Test_Ammo"), 5),
		-1);
	TestEqual(
		TEXT("Rejected batch leaves no items"),
		Inventory->GetTotalItemQuantity(TEXT("Test_Ammo")),
		0);

	TestNotEqual(
		TEXT("A fitting batch is accepted"),
		Inventory->AddItemAuto(TEXT("Test_Ammo"), 3),
		-1);
	TestEqual(
		TEXT("Quantity is split by MaxStackSize"),
		Inventory->GetGridItems().Num(),
		2);

	TestNotEqual(
		TEXT("Subsequent pickup merges into a partial stack"),
		Inventory->AddItemAuto(TEXT("Test_Ammo"), 1),
		-1);
	TestEqual(
		TEXT("Merged quantity is correct"),
		Inventory->GetTotalItemQuantity(TEXT("Test_Ammo")),
		4);
	TestEqual(
		TEXT("Merging does not consume another grid slot"),
		Inventory->GetGridItems().Num(),
		2);

	UInventoryComponent* OneCellInventory = NewObject<UInventoryComponent>();
	OneCellInventory->ItemTable = Inventory->ItemTable;
	OneCellInventory->GridWidth = 1;
	OneCellInventory->GridHeight = 1;

	TArray<FItemGrant> Grants;
	FItemGrant AmmoGrant;
	AmmoGrant.ItemID = TEXT("Test_Ammo");
	AmmoGrant.Quantity = 1;
	Grants.Add(AmmoGrant);
	FItemGrant RelicGrant;
	RelicGrant.ItemID = TEXT("Test_Relic");
	RelicGrant.Quantity = 1;
	Grants.Add(RelicGrant);

	TestFalse(
		TEXT("Combined grants share the same capacity preflight"),
		OneCellInventory->CanAddItems(Grants));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FChestOneShotTest,
	"Wangyi.Interaction.ChestOpensOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChestOneShotTest::RunTest(const FString& Parameters)
{
	UWorld* World = LootTestFixtures::MakeTestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}

	AMyCharacter* Character = World->SpawnActor<AMyCharacter>();
	if (!TestNotNull(TEXT("Interactor"), Character) ||
		!TestNotNull(TEXT("Inventory"), Character->InventoryComponent))
	{
		World->DestroyWorld(false);
		return false;
	}

	Character->InventoryComponent->ItemTable = LootTestFixtures::MakeItemTable();
	Character->InventoryComponent->GridWidth = 1;
	Character->InventoryComponent->GridHeight = 1;

	UChestData* ChestData = NewObject<UChestData>();
	ChestData->DisplayName = FText::FromString(TEXT("Test Chest"));
	ChestData->bDestroyAfterOpen = false;
	FChestLootEntry Loot;
	Loot.ItemID = TEXT("Test_Ammo");
	Loot.Quantity = 2;
	ChestData->LootEntries.Add(Loot);

	ALootChest* Chest = World->SpawnActor<ALootChest>();
	if (!TestNotNull(TEXT("Chest"), Chest))
	{
		World->DestroyWorld(false);
		return false;
	}
	Chest->ChestData = ChestData;

	TestTrue(
		TEXT("Chest implements the interaction interface"),
		Chest->Implements<UInteractableInterface>());
	TestTrue(
		TEXT("Configured chest can be opened"),
		Chest->TryOpen(Character));
	TestEqual(
		TEXT("Chest grants the configured quantity"),
		Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Ammo")),
		2);

	TestFalse(
		TEXT("Opened chest cannot be claimed twice"),
		Chest->TryOpen(Character));
	TestEqual(
		TEXT("Second interaction does not duplicate rewards"),
		Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Ammo")),
		2);

	World->DestroyWorld(false);
	return true;
}
#endif
