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
#include "Items/ItemPickup.h"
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
	FInventorySupplyUseTest,
	"Wangyi.Inventory.SupplyUseEvents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventorySupplyUseTest::RunTest(const FString& Parameters)
{
	UInventoryComponent* Inventory = NewObject<UInventoryComponent>();
	Inventory->ItemTable = LootTestFixtures::MakeItemTable();

	const int32 MedicalUID = Inventory->AddItemAuto(TEXT("Test_Med"), 2);
	TestNotEqual(TEXT("Medical stack can be added"), MedicalUID, -1);
	TestTrue(TEXT("One medical item can be used"), Inventory->UseItem(MedicalUID));
	TestEqual(
		TEXT("Using one medical item consumes exactly one"),
		Inventory->GetTotalItemQuantity(TEXT("Test_Med")),
		1);
	TestEqual(
		TEXT("Medical event carries item id"),
		Inventory->GetLastItemUsed().ItemID.ToString(),
		FString(TEXT("Test_Med")));
	TestTrue(
		TEXT("Medical event carries type"),
		Inventory->GetLastItemUsed().ItemType == EItemType::Medical);
	TestEqual(
		TEXT("Medical event carries quantity"),
		Inventory->GetLastItemUsed().Quantity,
		1);
	TestEqual(
		TEXT("Medical event carries effect amount"),
		Inventory->GetLastItemUsed().EffectValue,
		25);
	TestFalse(
		TEXT("Cannot consume more than the remaining stack"),
		Inventory->UseItem(MedicalUID, 2));

	const int32 AmmoUID = Inventory->AddItemAuto(TEXT("Test_Ammo"), 2);
	TestNotEqual(TEXT("Ammo stack can be added"), AmmoUID, -1);
	TestTrue(TEXT("Ammo can be used"), Inventory->UseItem(AmmoUID, 1));
	TestTrue(
		TEXT("Ammo event carries item type"),
		Inventory->GetLastItemUsed().ItemType == EItemType::Ammo);
	TestEqual(
		TEXT("Ammo event carries effect amount"),
		Inventory->GetLastItemUsed().EffectValue,
		30);

	const int32 RelicUID = Inventory->AddItemAuto(TEXT("Test_Relic"), 1);
	TestNotEqual(TEXT("Relic can be added"), RelicUID, -1);
	TestFalse(TEXT("Relic is not consumable"), Inventory->UseItem(RelicUID));
	TestEqual(
		TEXT("Rejected use leaves relic untouched"),
		Inventory->GetTotalItemQuantity(TEXT("Test_Relic")),
		1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FInventoryDropWorldTest,
	"Wangyi.Inventory.DropSpawnsPickup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventoryDropWorldTest::RunTest(const FString& Parameters)
{
	UWorld* World = LootTestFixtures::MakeTestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}

	AMyCharacter* Character = World->SpawnActor<AMyCharacter>();
	if (!TestNotNull(TEXT("Player"), Character) ||
		!TestNotNull(TEXT("Inventory"), Character->InventoryComponent))
	{
		World->DestroyWorld(false);
		return false;
	}

	Character->InventoryComponent->ItemTable = LootTestFixtures::MakeItemTable();
	const int32 UID = Character->InventoryComponent->AddItemAuto(TEXT("Test_Relic"), 1);
	TestNotEqual(TEXT("Relic can be added before drop"), UID, -1);

	AItemPickup* Pickup = Character->InventoryComponent->DropItemToWorld(UID, Character);
	if (!TestNotNull(TEXT("Dropped pickup is spawned"), Pickup))
	{
		World->DestroyWorld(false);
		return false;
	}
	TestEqual(
		TEXT("Dropping removes the inventory item"),
		Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Relic")),
		0);
	TestEqual(
		TEXT("Pickup keeps item id"),
		Pickup->ItemID.ToString(),
		FString(TEXT("Test_Relic")));
	TestEqual(TEXT("Pickup keeps quantity"), Pickup->StackCount, 1);
	TestFalse(TEXT("Dropped pickup requires manual interaction"), Pickup->bAutoPickupOnOverlap);

	TestTrue(TEXT("Dropped pickup can be collected again"), Pickup->TryPickup(Character));
	TestEqual(
		TEXT("Re-pickup restores inventory quantity"),
		Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Relic")),
		1);

	World->DestroyWorld(false);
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
