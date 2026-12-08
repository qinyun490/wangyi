#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Gameplay/RaidLoot.h"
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
        if (ItemID.IsNone() && Def->MaxStackSize > 2)
        {
            ItemID = Def->ItemID;
            StackLimit = FMath::Max(2, Def->MaxStackSize);
        }
        else if (!BlockedItemID.IsNone() == false && Def->ItemID != ItemID)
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

#endif
