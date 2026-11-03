// 系统: B 连锁宝箱与商店自动化测试
// 职责: 验证连锁只触发一次、购买扣款与强化只执行一次。
// 信号: 通过公开事件与终态验证。
// 方法: 使用内存物品表与最小世界，直接调用模块公开 API。
// 依赖: ALootChest、UShopComponent、AMyCharacter。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

#include "Engine/World.h"
#include "Inventory/InventoryComponent.h"
#include "Inventory/RunLootComponent.h"
#include "Inventory/ShopComponent.h"
#include "Items/ChestData.h"
#include "Items/LootChest.h"
#include "MyCharacter.h"
#include "Tests/LootTestFixtures.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FChestChainTest,
	"Wangyi.Chest.ChainUnlocksOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChestChainTest::RunTest(const FString& Parameters)
{
	UWorld* World = LootTestFixtures::MakeTestWorld();
	AMyCharacter* Character = World ? World->SpawnActor<AMyCharacter>() : nullptr;
	if (!TestNotNull(TEXT("Player"), Character))
	{
		return false;
	}
	Character->InventoryComponent->ItemTable = LootTestFixtures::MakeItemTable();

	UChestData* Data = NewObject<UChestData>();
	Data->bDestroyAfterOpen = false;
	FChestLootEntry Entry;
	Entry.ItemID = TEXT("Test_Ammo");
	Entry.Quantity = 1;
	Data->LootEntries.Add(Entry);

	ALootChest* Red = World->SpawnActor<ALootChest>();
	ALootChest* Blue = World->SpawnActor<ALootChest>();
	if (!TestNotNull(TEXT("Chests"), Red) || !TestNotNull(TEXT("Chests"), Blue))
	{
		return false;
	}
	Red->ChestData = Data;
	Red->UnlocksGroup = TEXT("GroupA");
	Blue->ChestData = Data;
	Blue->GroupID = TEXT("GroupA");
	Blue->bStartsLocked = true;
	Blue->bLocked = true;

	TestFalse(TEXT("Locked chest cannot open"), Blue->TryOpen(Character));
	TestTrue(TEXT("Red chest opens"), Red->TryOpen(Character));
	TestFalse(TEXT("Blue chest unlocked"), Blue->bLocked);
	TestFalse(TEXT("Red chest cannot give loot twice"), Red->TryOpen(Character));
	TestFalse(TEXT("Unlock is idempotent"), Blue->Unlock());
	TestTrue(TEXT("Blue chest opens after unlock"), Blue->TryOpen(Character));
	TestEqual(TEXT("Exactly two rewards granted"),
		Character->InventoryComponent->GetTotalItemQuantity(TEXT("Test_Ammo")), 2);

	Red->ResetChest();
	Blue->ResetChest();
	TestTrue(TEXT("Reset relocks blue chest"), Blue->bLocked);
	TestFalse(TEXT("Reset reopens red chest state"), Red->bOpened);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShopPurchaseTest,
	"Wangyi.Shop.PurchaseOnceAndReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShopPurchaseTest::RunTest(const FString& Parameters)
{
	URunLootComponent* RunLoot = NewObject<URunLootComponent>();
	UShopComponent* Shop = NewObject<UShopComponent>();

	FShopOffer Speed;
	Speed.OfferID = TEXT("Speed");
	Speed.Kind = EShopUpgradeKind::MoveSpeed;
	Speed.Price = 10;
	Speed.AmountPerLevel = 10;
	Speed.MaxLevel = 2;
	Shop->Offers.Add(Speed);
	FShopOffer Health;
	Health.OfferID = TEXT("Health");
	Health.Kind = EShopUpgradeKind::MaxHealth;
	Health.Price = 15;
	Health.AmountPerLevel = 20;
	Health.MaxLevel = 1;
	Shop->Offers.Add(Health);

	RunLoot->AddGold(12);
	TestTrue(TEXT("Insufficient gold rejected"),
		Shop->TryPurchase(TEXT("Health"), RunLoot) == EShopPurchaseResult::NotEnoughGold);
	TestEqual(TEXT("Rejected purchase keeps gold"), RunLoot->GetGold(), 12);
	TestEqual(TEXT("Rejected purchase gives no level"), Shop->GetLevel(TEXT("Health")), 0);

	TestTrue(TEXT("Affordable purchase succeeds"),
		Shop->TryPurchase(TEXT("Speed"), RunLoot) == EShopPurchaseResult::Success);
	TestEqual(TEXT("Gold deducted once"), RunLoot->GetGold(), 2);
	TestEqual(TEXT("Speed bonus applied once"), Shop->GetMoveSpeedBonusPercent(), 10);

	RunLoot->AddGold(20);
	TestTrue(TEXT("Second level succeeds"),
		Shop->TryPurchase(TEXT("Speed"), RunLoot) == EShopPurchaseResult::Success);
	TestTrue(TEXT("Max level rejected"),
		Shop->TryPurchase(TEXT("Speed"), RunLoot) == EShopPurchaseResult::MaxedOut);
	TestEqual(TEXT("Maxed purchase does not charge"), RunLoot->GetGold(), 12);
	TestTrue(TEXT("Unknown offer rejected"),
		Shop->TryPurchase(TEXT("Nope"), RunLoot) == EShopPurchaseResult::UnknownOffer);

	TestTrue(TEXT("Health purchase succeeds"),
		Shop->TryPurchase(TEXT("Health"), RunLoot) == EShopPurchaseResult::Success);
	TestEqual(TEXT("Health bonus"), Shop->GetMaxHealthBonus(), 20);

	RunLoot->FinalizeFailure();
	TestTrue(TEXT("Finished run blocks purchases"),
		Shop->TryPurchase(TEXT("Speed"), RunLoot) == EShopPurchaseResult::RunFinished);

	Shop->ResetForNewRun();
	TestEqual(TEXT("Reset clears speed bonus"), Shop->GetMoveSpeedBonusPercent(), 0);
	TestEqual(TEXT("Reset clears health bonus"), Shop->GetMaxHealthBonus(), 0);
	return true;
}
#endif
