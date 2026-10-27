// 系统: B 金币、遗物与结算数据自动化测试
// 职责: 验证金币唯一出口、一次性拾取、遗物快照和失败/重开清空规则。
// 信号: 通过公开终态与事件结果间接验证。
// 方法: 使用内存物品表直接调用模块公开 API，不依赖真实资产。
// 依赖: URunLootComponent、AGoldPickup、AItemPickup、ACharacter。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

#include "Engine/World.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/RunLootComponent.h"
#include "Items/GoldPickup.h"
#include "Items/ItemPickup.h"
#include "MyCharacter.h"
#include "Tests/LootTestFixtures.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRunLootGoldRulesTest,
	"Wangyi.RunLoot.GoldAndSpending",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLootGoldRulesTest::RunTest(const FString& Parameters)
{
	URunLootComponent* RunLoot = NewObject<URunLootComponent>();
	TestFalse(TEXT("Zero gold cannot be added"), RunLoot->AddGold(0));
	TestTrue(TEXT("Positive gold is added"), RunLoot->AddGold(5));
	TestEqual(TEXT("Gold balance increased"), RunLoot->GetGold(), 5);

	TestFalse(TEXT("Insufficient gold cannot be spent"), RunLoot->TrySpendGold(6));
	TestEqual(TEXT("Failed purchase does not deduct"), RunLoot->GetGold(), 5);
	TestTrue(TEXT("Affordable purchase succeeds"), RunLoot->TrySpendGold(3));
	TestEqual(TEXT("Gold balance is deducted once"), RunLoot->GetGold(), 2);

	TestTrue(TEXT("Failure finalization succeeds"), RunLoot->FinalizeFailure());
	TestEqual(TEXT("Failure removes in-run gold"), RunLoot->GetGold(), 0);
	TestFalse(TEXT("Finalized run cannot gain gold"), RunLoot->AddGold(1));
	TestFalse(TEXT("Finalized run cannot spend gold"), RunLoot->TrySpendGold(1));
	RunLoot->ResetForNewRun();
	TestEqual(TEXT("Reset clears gold"), RunLoot->GetGold(), 0);
	TestFalse(TEXT("Reset clears finalized state"), RunLoot->IsFinalized());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FRunLootSnapshotAndPickupTest,
	"Wangyi.RunLoot.SnapshotPickupsAndReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRunLootSnapshotAndPickupTest::RunTest(const FString& Parameters)
{
	UWorld* World = LootTestFixtures::MakeTestWorld();
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}

	AMyCharacter* Character = World->SpawnActor<AMyCharacter>();
	if (!TestNotNull(TEXT("Player"), Character) ||
		!TestNotNull(TEXT("Inventory"), Character->InventoryComponent) ||
		!TestNotNull(TEXT("Run loot"), Character->RunLootComponent))
	{
		World->DestroyWorld(false);
		return false;
	}

	Character->InventoryComponent->ItemTable = LootTestFixtures::MakeItemTable();
	Character->InventoryComponent->GridWidth = 4;
	Character->InventoryComponent->GridHeight = 4;
	Character->InventoryComponent->AddItemAuto(TEXT("Test_Relic"), 2);
	Character->InventoryComponent->AddItemAuto(TEXT("Test_Ammo"), 1);
	Character->RunLootComponent->AddGold(7);

	const FRunLootSnapshot Snapshot =
		Character->RunLootComponent->CaptureSnapshot(Character->InventoryComponent);
	TestEqual(TEXT("Snapshot keeps remaining gold"), Snapshot.Gold, 7);
	TestEqual(TEXT("Snapshot contains one relic type"), Snapshot.Relics.Num(), 1);
	if (Snapshot.Relics.Num() == 1)
	{
		TestEqual(TEXT("Relic quantity is aggregated"),
			Snapshot.Relics[0].Quantity, 2);
	}
	TestEqual(TEXT("Relic value uses item definition"),
		Snapshot.TotalRelicValue, 50);

	TestTrue(TEXT("Extraction finalizes once"),
		Character->RunLootComponent->FinalizeExtraction(Character->InventoryComponent));
	TestFalse(TEXT("Second extraction does not settle again"),
		Character->RunLootComponent->FinalizeExtraction(Character->InventoryComponent));
	TestTrue(TEXT("Final outcome is extraction"),
		Character->RunLootComponent->GetLastResult().Outcome == ERunLootOutcome::Extracted);

	AGoldPickup* GoldPickup = World->SpawnActor<AGoldPickup>();
	if (TestNotNull(TEXT("Gold pickup"), GoldPickup))
	{
		GoldPickup->bDestroyAfterPickup = false;
		GoldPickup->GoldAmount = 3;
		TestFalse(TEXT("Finalized run rejects further pickups"),
			GoldPickup->TryCollect(Character));
	}

	Character->RunLootComponent->ResetForNewRun();
	TestTrue(TEXT("Pickup works after restart"),
		Character->RunLootComponent->AddGold(3));
	TestTrue(TEXT("Gold pickup can be collected"),
		GoldPickup && GoldPickup->TryCollect(Character));
	TestEqual(TEXT("Gold pickup adds configured amount"),
		Character->RunLootComponent->GetGold(), 6);
	TestFalse(TEXT("Same gold pickup cannot be collected twice"),
		GoldPickup && GoldPickup->TryCollect(Character));

	const TArray<FInventoryItem> ItemsBeforeDrop =
		Character->InventoryComponent->GetGridItems();
	if (!ItemsBeforeDrop.IsEmpty())
	{
		Character->InventoryComponent->DropItem(ItemsBeforeDrop[0].UID);
	}
	AItemPickup* RelicPickup = World->SpawnActor<AItemPickup>();
	if (TestNotNull(TEXT("Relic pickup"), RelicPickup))
	{
		RelicPickup->bDestroyAfterPickup = false;
		RelicPickup->bAutoPickupOnOverlap = false;
		RelicPickup->ItemID = TEXT("Test_Relic");
		RelicPickup->StackCount = 1;
		TestTrue(TEXT("Manual relic pickup succeeds"),
			RelicPickup->TryPickup(Character));
		TestEqual(TEXT("Relic enters inventory"),
			Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Relic")), 2);
		TestFalse(TEXT("Same relic pickup cannot be collected twice"),
			RelicPickup->TryPickup(Character));
	}

	TestTrue(TEXT("Failure finalizes once"),
		Character->RunLootComponent->FinalizeFailure());
	TestEqual(TEXT("Failure result has empty snapshot"),
		Character->RunLootComponent->GetLastResult().Snapshot.Relics.Num(), 0);
	TestEqual(TEXT("Failure result does not carry gold"),
		Character->RunLootComponent->GetLastResult().Snapshot.Gold, 0);

	Character->RunLootComponent->ResetForNewRun();
	TestFalse(TEXT("Restart clears final state"),
		Character->RunLootComponent->IsFinalized());
	TestEqual(TEXT("Restart clears gold"), Character->RunLootComponent->GetGold(), 0);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemPickupFullInventoryTest,
	"Wangyi.RunLoot.ItemPickupRejectsFullInventory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemPickupFullInventoryTest::RunTest(const FString& Parameters)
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
	Character->InventoryComponent->GridWidth = 1;
	Character->InventoryComponent->GridHeight = 1;
	Character->InventoryComponent->AddItemAuto(TEXT("Test_Ammo"), 2);

	AItemPickup* RelicPickup = World->SpawnActor<AItemPickup>();
	if (TestNotNull(TEXT("Relic pickup"), RelicPickup))
	{
		RelicPickup->bDestroyAfterPickup = false;
		RelicPickup->bAutoPickupOnOverlap = false;
		RelicPickup->ItemID = TEXT("Test_Relic");
		TestFalse(TEXT("Full inventory rejects relic pickup"),
			RelicPickup->TryPickup(Character));
		TestFalse(TEXT("Rejected pickup remains collectible"),
			RelicPickup->IsCollected());
		TestEqual(TEXT("Rejected pickup adds no relic"),
			Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Relic")), 0);
	}

	World->DestroyWorld(false);
	return true;
}
#endif
