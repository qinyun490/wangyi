#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Game/RaidAccountSave.h"
#include "Quests/CampNetworkComponent.h"
#include "Quests/CampNetworkTypes.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/GameInstance.h"

namespace
{
void FillInventory(FRaidCampSnapshot& Snapshot)
{
    for (int32 Index = 0; Index < 180; ++Index)
    {
        FInventoryItem& Item = Snapshot.Warehouse.AddDefaulted_GetRef();
        Item.UID = 1000 + Index;
        Item.ItemID = TEXT("RuinsShard");
        Item.GridX = Index % 8;
        Item.GridY = Index / 8;
        Item.StackCount = 1;
        Item.bRotated = Index % 3 == 0;
    }
    for (int32 Index = 0; Index < 9; ++Index)
    {
        FInventoryItem& Item = Snapshot.Safe.AddDefaulted_GetRef();
        Item.UID = 2000 + Index;
        Item.ItemID = TEXT("FieldWrap");
        Item.GridX = Index % 3;
        Item.GridY = Index / 3;
    }
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampNetworkRoundTripTest,
    "Wangyi.Network.CampSnapshotRoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCampNetworkRoundTripTest::RunTest(const FString&)
{
    FRaidCampSnapshot Source;
    Source.Revision = 17;
    Source.DeltaBaseRevision = 16;
    Source.Credits = 321;
    Source.WarehouseRows = 40;
    Source.ShopLevel = 2;
    Source.CraftLevel = 3;
    Source.StorageLevel = 2;
    Source.ActiveQuest = TEXT("Delivery");
    Source.QuestProgress = 2;
    Source.CompletedQuests = {TEXT("First"), TEXT("Second")};
    Source.Warehouse.AddDefaulted();
    Source.Warehouse.Last().UID = 7;
    Source.Warehouse.Last().ItemID = TEXT("SurveyBlade");
    Source.Warehouse.Last().bRotated = true;
    Source.Pack.AddDefaulted();
    Source.Pack.Last().UID = 8;
    Source.Pack.Last().ItemID = TEXT("FieldKit");
    Source.RemovedWarehouse.Add(42);
    Source.RemovedSafe.Add(43);
    FillInventory(Source);

    FCampNetworkSnapshot Network;
    CampSnapshotToNetwork(Source, Network);
    TestEqual(TEXT("集合转换为数组"), Network.CompletedQuests.Num(), 2);
    TestEqual(TEXT("任务进度保留"), Network.QuestProgress, 2);

    FCampCommandResponse Response;
    Response.RequestId = 91;
    Response.Operation = ECampCommandType::OpenStation;
    Response.bHasSnapshot = true;
    Response.Snapshot = Network;

    TArray<FCampCommandResponse> Chunks;
    UCampNetworkComponent::SplitResponse(Response, Chunks);
    TestTrue(TEXT("大型快照被拆分为多个分页"), Chunks.Num() > 1);
    for (const FCampCommandResponse& Chunk : Chunks)
    {
        const int32 Elements = Chunk.Snapshot.Warehouse.Num() + Chunk.Snapshot.Pack.Num() +
            Chunk.Snapshot.Safe.Num() + Chunk.Snapshot.RemovedWarehouse.Num() +
            Chunk.Snapshot.RemovedPack.Num() + Chunk.Snapshot.RemovedSafe.Num();
        TestTrue(TEXT("单个可靠 RPC 携带的元素数量有上限"),
            Elements <= UCampNetworkComponent::MaxElementsPerChunk);
    }

    FCampCommandResponse Merged;
    TestTrue(TEXT("分页可以重新合并"), UCampNetworkComponent::MergeChunks(Chunks, Merged));
    TestEqual(TEXT("合并后请求号不变"), Merged.RequestId, 91);
    TestEqual(TEXT("合并后仓库数量一致"), Merged.Snapshot.Warehouse.Num(), Network.Warehouse.Num());
    TestEqual(TEXT("合并后保险箱数量一致"), Merged.Snapshot.Safe.Num(), Network.Safe.Num());
    TestEqual(TEXT("合并后删除项数量一致"),
        Merged.Snapshot.RemovedWarehouse.Num(), Network.RemovedWarehouse.Num());
    TestTrue(TEXT("合并后物品顺序保持"),
        Merged.Snapshot.Warehouse[0].UID == Network.Warehouse[0].UID &&
        Merged.Snapshot.Warehouse.Last().UID == Network.Warehouse.Last().UID);

    FRaidCampSnapshot Restored;
    CampSnapshotFromNetwork(Merged.Snapshot, Restored);
    TestEqual(TEXT("客户端还原版本"), Restored.Revision, 17);
    TestEqual(TEXT("客户端还原增量基线"), Restored.DeltaBaseRevision, 16);
    TestEqual(TEXT("客户端还原委托币"), Restored.Credits, 321);
    TestEqual(TEXT("客户端还原已完成任务"), Restored.CompletedQuests.Num(), 2);
    TestTrue(TEXT("客户端还原任务标识"), Restored.CompletedQuests.Contains(TEXT("Second")));
    TestEqual(TEXT("客户端还原仓库"), Restored.Warehouse.Num(), Source.Warehouse.Num());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampSnapshotApplyTest,
    "Wangyi.Network.CampSnapshotApply",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCampSnapshotApplyTest::RunTest(const FString&)
{
    // 客户端缓存只由游戏实例子系统持有；这里不启动世界，直接验证快照应用逻辑。
    auto* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Quests = NewObject<URuinsQuests>(GameInstance);
    Quests->State = NewObject<URuinsQuestSave>(Quests);
    Quests->Warehouse = NewObject<UInventoryComponent>(Quests);
    Quests->Warehouse->GridWidth = 8;
    Quests->Warehouse->GridHeight = 32;
    Quests->Safe = NewObject<UInventoryComponent>(Quests);
    Quests->Safe->GridWidth = 3;
    Quests->Safe->GridHeight = 3;
    Quests->CampPack = NewObject<UInventoryComponent>(Quests);

    FCampCommandResponse Full;
    Full.RequestId = 1;
    Full.Operation = ECampCommandType::OpenStation;
    Full.bSuccess = true;
    Full.bHasSnapshot = true;
    Full.Snapshot.Revision = 5;
    Full.Snapshot.Credits = 42;
    Full.Snapshot.WarehouseRows = 40;
    Full.Snapshot.ActiveQuest = TEXT("Delivery");
    Full.Snapshot.CompletedQuests.Add(TEXT("First"));
    FInventoryItem First;
    First.UID = 1;
    First.ItemID = TEXT("RuinsShard");
    First.StackCount = 2;
    Full.Snapshot.Warehouse.Add(First);
    FInventoryItem SafeItem;
    SafeItem.UID = 99;
    SafeItem.ItemID = TEXT("SurveyBlade");
    Full.Snapshot.Safe.Add(SafeItem);

    TestTrue(TEXT("完整快照应用成功"), Quests->ApplyCampSnapshot(Full));
    TestEqual(TEXT("委托币已更新"), Quests->State->Credits, 42);
    TestEqual(TEXT("仓库行数已更新"), Quests->State->WarehouseRows, 40);
    TestEqual(TEXT("仓库高度已更新"), Quests->Warehouse->GridHeight, 40);
    TestEqual(TEXT("仓库物品已载入"), Quests->Warehouse->Contents().Num(), 1);
    TestEqual(TEXT("保险箱物品已载入"), Quests->Safe->Contents().Num(), 1);
    TestTrue(TEXT("进行中任务已更新"), Quests->State->Active == TEXT("Delivery"));
    TestTrue(TEXT("已完成任务已更新"), Quests->State->Completed.Contains(TEXT("First")));

    FCampCommandResponse Delta;
    Delta.RequestId = 2;
    Delta.Operation = ECampCommandType::MoveItem;
    Delta.bSuccess = true;
    Delta.bHasSnapshot = true;
    Delta.Snapshot.Revision = 6;
    Delta.Snapshot.DeltaBaseRevision = 5;
    Delta.Snapshot.Credits = 40;
    FInventoryItem Second;
    Second.UID = 2;
    Second.ItemID = TEXT("RuinsShard");
    Second.GridX = 1;
    Second.StackCount = 1;
    Delta.Snapshot.Warehouse.Add(Second);

    TestTrue(TEXT("基线匹配的增量应用成功"), Quests->ApplyCampSnapshot(Delta));
    TestEqual(TEXT("增量后余额更新"), Quests->State->Credits, 40);
    TestEqual(TEXT("增量把新物品并入仓库"), Quests->Warehouse->Contents().Num(), 2);
    TestTrue(TEXT("原有物品仍然存在"), Quests->Warehouse->FindItem(1, Second));

    FCampCommandResponse Removed;
    Removed.RequestId = 3;
    Removed.Operation = ECampCommandType::MoveItem;
    Removed.bSuccess = true;
    Removed.bHasSnapshot = true;
    Removed.Snapshot.Revision = 7;
    Removed.Snapshot.DeltaBaseRevision = 6;
    Removed.Snapshot.Credits = 40;
    Removed.Snapshot.RemovedWarehouse.Add(1);
    TestTrue(TEXT("删除项增量应用成功"), Quests->ApplyCampSnapshot(Removed));
    TestEqual(TEXT("删除项从仓库移除"), Quests->Warehouse->Contents().Num(), 1);

    FCampCommandResponse Stale;
    Stale.RequestId = 4;
    Stale.Operation = ECampCommandType::MoveItem;
    Stale.bSuccess = true;
    Stale.bHasSnapshot = true;
    Stale.Snapshot.Revision = 9;
    Stale.Snapshot.DeltaBaseRevision = 5;
    TestFalse(TEXT("过期增量被拒绝"), Quests->ApplyCampSnapshot(Stale));
    TestEqual(TEXT("拒绝后不修改余额"), Quests->State->Credits, 40);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampNetworkLegacyAdapterTest,
    "Wangyi.Network.CampCommandAdapter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCampNetworkLegacyAdapterTest::RunTest(const FString&)
{
    FCampCommandRequest Request;
    FString Error;

    TestTrue(TEXT("解析移动命令"),
        CampCommandFromLegacy(TEXT("move|3|1|0|42|1|2|4|-1"), 9, Request, Error));
    TestEqual(TEXT("移动命令请求号"), Request.RequestId, 9);
    TestTrue(TEXT("移动命令操作类型"), Request.Operation == ECampCommandType::MoveItem);
    TestEqual(TEXT("移动命令版本"), Request.ExpectedRevision, 3);
    TestEqual(TEXT("移动命令来源容器"), int32(Request.FromContainer), 1);
    TestEqual(TEXT("移动命令目标容器"), int32(Request.ToContainer), 0);
    TestEqual(TEXT("移动命令物品编号"), Request.ItemUID, 42);
    TestTrue(TEXT("移动命令旋转标记"), Request.bRotated);
    TestTrue(TEXT("移动命令目标格"), Request.Cell == FIntPoint(2, 4));
    TestEqual(TEXT("移动命令槽位"), Request.SlotIndex, -1);

    TArray<FString> Args;
    TestTrue(TEXT("服务端适配器接受合法请求"), CampCommandToLegacyArgs(Request, Args, Error));
    TestEqual(TEXT("服务端命令与原有格式一致"),
        FString::Join(Args, TEXT("|")), FString(TEXT("move|3|1|0|42|1|2|4|-1")));

    TestTrue(TEXT("解析交易命令"),
        CampCommandFromLegacy(TEXT("order|5|2|1|7|3"), 10, Request, Error));
    TestTrue(TEXT("交易命令操作类型"), Request.Operation == ECampCommandType::CampOrder);
    TestTrue(TEXT("交易命令适配"), CampCommandToLegacyArgs(Request, Args, Error));
    TestEqual(TEXT("交易命令格式"), FString::Join(Args, TEXT("|")), FString(TEXT("order|5|2|1|7|3")));

    TestFalse(TEXT("拒绝不完整命令"),
        CampCommandFromLegacy(TEXT("move|3|1"), 11, Request, Error));
    TestTrue(TEXT("错误有说明"), !Error.IsEmpty());

    Request = FCampCommandRequest();
    Request.Operation = ECampCommandType::MoveItem;
    Request.ExpectedRevision = INDEX_NONE;
    TestFalse(TEXT("缺少版本时服务端适配器拒绝"),
        CampCommandToLegacyArgs(Request, Args, Error));
    TestFalse(TEXT("未知操作不能复用命令适配器"),
        CampCommandToLegacyArgs([]{
            FCampCommandRequest Unknown;
            Unknown.Operation = ECampCommandType::OpenStation;
            Unknown.ExpectedRevision = 1;
            return Unknown;
        }(), Args, Error));
    return true;
}
#endif
