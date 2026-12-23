#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Gameplay/RaidLoot.h"
#include "Gameplay/RaidInventoryTypes.h"
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/World.h"
#include "Inventory/InventoryComponent.h"

namespace
{
    int32 CountOf(const UInventoryComponent* Bag, FName ItemID)
    {
        int32 Total = 0;
        for (const FInventoryItem& Item : Bag->GetGridItems())
            if (Item.ItemID == ItemID) Total += Item.StackCount;
        for (const FInventorySlot& Slot : Bag->GetSlots())
            if (Slot.Item.ItemID == ItemID) Total += Slot.Item.StackCount;
        return Total;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidTransferAlgorithmsTest,
    "Wangyi.Inventory.RaidTransferAlgorithms",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidTransferAlgorithmsTest::RunTest(const FString&)
{
    UDataTable* Definitions = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    if (!TestNotNull(TEXT("物品定义表"), Definitions)) return false;

    // 从真实物品表选一个可堆叠物品，避免测试依赖固定物品 ID。
    FName ItemID = NAME_None;
    FName BlockedItemID = NAME_None;
    int32 StackLimit = 1;
    for (const FName& Row : Definitions->GetRowNames())
    {
        const FItemDefinition* Def = Definitions->FindRow<FItemDefinition>(Row, TEXT("RaidTransfer"));
        if (!Def) continue;
        // 2026-12-23 换用 main 版 DT_物品总表后：按尺寸挑（2×1 背包能放下的可堆叠物品 / 1×1 阻塞物），
        // 否则表里排在前面的可堆叠大件放不进 2×1，测试误报。
        if (ItemID.IsNone() && Def->MaxStackSize > 2 && Def->SizeX >= 1 && Def->SizeX <= 2 && Def->SizeY == 1)
        {
            ItemID = Def->ItemID;
            StackLimit = FMath::Max(2, Def->MaxStackSize);
        }
        else if (BlockedItemID.IsNone() && Def->ItemID != ItemID && Def->SizeX == 1 && Def->SizeY == 1)
        {
            BlockedItemID = Def->ItemID;
        }
    }
    if (!TestTrue(TEXT("物品表存在可堆叠物品"), !ItemID.IsNone() && StackLimit > 2)) return false;
    if (BlockedItemID.IsNone()) BlockedItemID = ItemID;

    auto MakeBag = [Definitions](int32 Width, int32 Height)
    {
        UInventoryComponent* Bag = NewObject<UInventoryComponent>();
        Bag->ItemTable = Definitions;
        Bag->GridWidth = Width;
        Bag->GridHeight = Height;
        Bag->Slots.Reset();
        return Bag;
    };

    // 目标堆叠溢出：目标格先放 Limit-2，来源再放 5，剩余部分应进入另一格，总数守恒。
    UInventoryComponent* Source = MakeBag(2, 1);
    UInventoryComponent* Target = MakeBag(2, 1);
    const int32 TargetCount = FMath::Max(1, StackLimit - 2);
    const int32 SourceCount = 5;
    if (!TestTrue(TEXT("来源放入物品"), Source->AddItemToGrid(ItemID, 0, 0, SourceCount) > 0)) return false;
    if (!TestTrue(TEXT("目标放入物品"), Target->AddItemToGrid(ItemID, 0, 0, TargetCount) > 0)) return false;
    const int32 Before = CountOf(Source, ItemID) + CountOf(Target, ItemID);
    const int32 SourceUID = Source->GetGridItems()[0].UID;
    const bool bMoved = Target->Transfer(Source, SourceUID, false, FIntPoint(0, 0), INDEX_NONE);
    TestTrue(TEXT("跨容器部分转移成功"), bMoved);
    TestEqual(TEXT("来源已清空"), CountOf(Source, ItemID), 0);
    TestEqual(TEXT("目标总数守恒"), CountOf(Target, ItemID), Before);

    // 目标没有剩余空间：失败时来源数量不变。
    if (BlockedItemID != ItemID)
    {
        UInventoryComponent* BlockedSource = MakeBag(1, 1);
        UInventoryComponent* BlockedTarget = MakeBag(1, 1);
        if (BlockedSource->AddItemToGrid(ItemID, 0, 0, 5) > 0 &&
            BlockedTarget->AddItemToGrid(BlockedItemID, 0, 0, 1) > 0)
        {
            const int32 BlockedUID = BlockedSource->GetGridItems()[0].UID;
            TestFalse(TEXT("无空间时转移被拒绝"),
                BlockedTarget->CanTransfer(BlockedSource, BlockedUID, false, FIntPoint(0, 0), INDEX_NONE));
            TestFalse(TEXT("无空间时 Transfer 不执行"),
                BlockedTarget->Transfer(BlockedSource, BlockedUID, false, FIntPoint(0, 0), INDEX_NONE));
            TestEqual(TEXT("失败不丢来源物品"), CountOf(BlockedSource, ItemID), 5);
            TestEqual(TEXT("失败不改目标"), CountOf(BlockedTarget, ItemID), 0);
        }
    }

    // 自身背包内部移动：网格内位置改变，总数量不变。
    UInventoryComponent* Own = MakeBag(2, 1);
    const int32 UID = Own->AddItemToGrid(ItemID, 0, 0, 7);
    TestTrue(TEXT("自身整理成功"), Own->MoveDraggedItem(Own, UID, false, FIntPoint(1, 0), INDEX_NONE));
    TestEqual(TEXT("自身移动总量不变"), CountOf(Own, ItemID), 7);
    FInventoryItem Moved;
    TestTrue(TEXT("物品仍可找到"), Own->FindItem(UID, Moved));
    TestEqual(TEXT("物品移动到新格"), Moved.GridX, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidRequestCacheTest,
    "Wangyi.Inventory.RaidRequestCache",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidRequestCacheTest::RunTest(const FString&)
{
    FRaidRequestCache Cache;
    auto MakeTransfer = [](int32 Id, bool bSuccess)
    {
        FRaidItemTransferResult Result;
        Result.RequestId = Id;
        Result.bSuccess = bSuccess;
        Result.SelfVersion = Id + 100;
        return Result;
    };

    Cache.StoreTransfer(MakeTransfer(101, true));
    TestTrue(TEXT("成功请求 101 可查询"), Cache.TransferResults.Contains(101));
    // 同编号失败结果不得覆盖已经完成的成功响应，也不得重复追加顺序记录。
    Cache.StoreTransfer(MakeTransfer(101, false));
    FRaidItemTransferResult Cached;
    TestTrue(TEXT("101 仍可查询"), Cache.FindTransfer(101, Cached));
    TestTrue(TEXT("101 仍是成功结果"), Cached.bSuccess);
    TestEqual(TEXT("重复编号不重复追加顺序"), Cache.TransferOrder.Num(), 1);

    Cache.StoreTransfer(MakeTransfer(102, false));
    TestTrue(TEXT("失败请求 102 被独立保存"), Cache.FindTransfer(102, Cached) && !Cached.bSuccess);
    TestTrue(TEXT("101 成功缓存未被 102 污染"), Cache.FindTransfer(101, Cached) && Cached.bSuccess);

    for (int32 Id = 103; Id <= 140; ++Id) Cache.StoreTransfer(MakeTransfer(Id, true));
    TestEqual(TEXT("缓存容量受限"), Cache.TransferOrder.Num(), 32);
    TestEqual(TEXT("最大已处理编号保留"), Cache.LastTransferId, 140);
    TestFalse(TEXT("最旧请求已淘汰"), Cache.FindTransfer(101, Cached));
    TestTrue(TEXT("最新请求可用"), Cache.FindTransfer(140, Cached));

    Cache.Reset();
    TestEqual(TEXT("重置后最大编号为零"), Cache.LastTransferId, 0);
    TestFalse(TEXT("重置后无缓存"), Cache.FindTransfer(140, Cached));

    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
        ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("请求会话测试世界"), World)) return false;
    auto* Character = World->SpawnActor<ARuinsMapCharacter>(ARuinsMapCharacter::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator);
    if (TestNotNull(TEXT("请求会话角色"), Character))
    {
        Character->BeginRaidRequestSession(7);
        TestEqual(TEXT("会话初始化"), Character->GetRaidRequestSessionId(), 7);
        for (int32 I = 0; I < 5; ++I)
            Character->SetNetworkRaidStatus(100.f - I, 0.f, false, uint8(EExtractionResult::Playing));
        TestEqual(TEXT("SetNetworkRaidStatus 不重置会话"), Character->GetRaidRequestSessionId(), 7);
    }
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidContainerMatrixTest,
    "Wangyi.Inventory.RaidContainerMatrix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidContainerMatrixTest::RunTest(const FString&)
{
    UDataTable* Definitions = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();    if (!TestNotNull(TEXT("物品定义表"), Definitions)) return false;
    FName WeaponID = NAME_None;
    FName SmallWeaponID = NAME_None;
    for (const FName& Row : Definitions->GetRowNames())
    {
        const FItemDefinition* Def = Definitions->FindRow<FItemDefinition>(Row, TEXT("RaidMatrix"));
        if (!Def || Def->Type != EItemType::Weapon) continue;
        if (WeaponID.IsNone() && Def->SizeX >= 3 && Def->SizeY >= 3) WeaponID = Def->ItemID;
        if (SmallWeaponID.IsNone() && Def->SizeX <= 2 && Def->SizeY <= 3) SmallWeaponID = Def->ItemID;
    }
    if (!TestTrue(TEXT("存在可装备武器"), !WeaponID.IsNone())) return false;
    if (SmallWeaponID.IsNone()) SmallWeaponID = WeaponID;

    auto MakeBag = [Definitions](int32 W, int32 H, bool bSlots)
    {
        UInventoryComponent* Bag = NewObject<UInventoryComponent>();
        Bag->ItemTable = Definitions;
        Bag->GridWidth = W; Bag->GridHeight = H;
        if (!bSlots) Bag->Slots.Reset();
        return Bag;
    };

    // 外部容器（宝箱/附近/保险箱共用 Inventory 事务）直接放入空装备槽。
    UInventoryComponent* Chest = MakeBag(4, 4, false);
    UInventoryComponent* Pack = MakeBag(4, 4, true);
    const int32 UID = Chest->AddItemToGrid(WeaponID, 0, 0, 1);
    TestTrue(TEXT("外部物品直接装备"), Pack->Transfer(Chest, UID, false, FIntPoint::ZeroValue, 0));
    TestEqual(TEXT("来源已移除"), CountOf(Chest, WeaponID), 0);
    TestEqual(TEXT("装备槽已占用"), Pack->GetSlots()[0].Item.ItemID, WeaponID);

    // 占用槽交换：新武器进入装备槽，旧武器回到来源原格。
    const int32 SwapUID = Chest->AddItemToGrid(WeaponID, 0, 0, 1);
    TestTrue(TEXT("占用槽交换"), Pack->TransferWithSlotSwap(Chest, SwapUID, false, 0));
    TestEqual(TEXT("新武器在槽内"), Pack->GetSlots()[0].Item.UID, SwapUID);
    TestEqual(TEXT("旧武器回到来源"), CountOf(Chest, WeaponID), 1);
    TestEqual(TEXT("交换数量守恒"), CountOf(Chest, WeaponID) + CountOf(Pack, WeaponID), 2);

    // 来源没有合法位置安置旧装备时整体拒绝，不覆盖槽位、不丢物品。
    UInventoryComponent* Tiny = MakeBag(2, 3, false);
    const int32 TinyUID = Tiny->AddItemToGrid(SmallWeaponID, 0, 0, 1);
    TestTrue(TEXT("小武器可放入来源"), TinyUID != INDEX_NONE);
    TestFalse(TEXT("旧装备无处安置时拒绝交换"), Pack->TransferWithSlotSwap(Tiny, TinyUID, false, 0));
    TestEqual(TEXT("失败后槽位仍是原装备"), Pack->GetSlots()[0].Item.UID, SwapUID);
    TestEqual(TEXT("失败后来源物品仍在"), CountOf(Tiny, SmallWeaponID), 1);

    // 宝箱/外部容器之间直接网格转移。
    UInventoryComponent* Nearby = MakeBag(3, 3, false);
    UInventoryComponent* Safe = MakeBag(3, 3, false);
    const int32 NearbyUID = Nearby->AddItemToGrid(WeaponID, 0, 0, 1);
    TestTrue(TEXT("附近物品直接进保险箱"), Safe->Transfer(Nearby, NearbyUID, false, FIntPoint::ZeroValue, INDEX_NONE));
    TestEqual(TEXT("附近来源清空"), CountOf(Nearby, WeaponID), 0);
    TestEqual(TEXT("保险箱收到物品"), CountOf(Safe, WeaponID), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRaidLootDeltaTest,
    "Wangyi.Inventory.RaidLootDelta",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRaidLootDeltaTest::RunTest(const FString&)
{
    TMap<FName, int32> Initial;
    Initial.Add(TEXT("SurveyBlade"), 1);
    Initial.Add(TEXT("StoneVest"), 1);
    // 带入物品在背包/保险箱之间来回移动、合并堆叠后仍是原数量。
    TMap<FName, int32> Final;
    Final.Add(TEXT("SurveyBlade"), 1);
    Final.Add(TEXT("StoneVest"), 1);
    Final.Add(TEXT("MistPearl"), 3);
    const TArray<FInventoryItem> Delta = ComputeRaidLootDelta(Initial, Final);
    TestEqual(TEXT("只产生一条新战利品"), Delta.Num(), 1);
    TestEqual(TEXT("新战利品按数量统计"), Delta[0].StackCount, 3);
    TestEqual(TEXT("新战利品 ID"), Delta[0].ItemID, FName(TEXT("MistPearl")));

    // 原有物品被消耗后不再算负增量；新物品合并到原有堆叠也按净增量统计。
    Final.FindOrAdd(TEXT("SurveyBlade")) = 1;
    Final.FindOrAdd(TEXT("MistPearl")) = 3;
    const TArray<FInventoryItem> Delta2 = ComputeRaidLootDelta(Initial, Final);
    TestEqual(TEXT("重复计算结果稳定"), Delta2.Num(), 1);
    TestEqual(TEXT("净增量不受 UID 影响"), Delta2[0].StackCount, 3);
    return true;
}

#endif
