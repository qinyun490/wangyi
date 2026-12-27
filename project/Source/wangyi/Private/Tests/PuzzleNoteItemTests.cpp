// 系统：测试 / 职责：密码纸条物品化回归——物品定义静态兜底、ItemID 映射与幂等揭示、背包自动消耗 / 信号：无 / 方法：Wangyi.Puzzle.NoteItems, Wangyi.Puzzle.NoteItemReveal, Wangyi.Puzzle.NoteAutoConsume / 依赖：URuinsPuzzleSubsystem, UInventoryComponent, URaidLootSettings
// 挂载场景：UE 自动化测试（EditorContext + EngineFilter），无头可跑；场景容器放置与真机拖拽由 90 秒无头与真机复核

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"

namespace
{
FInventoryItem PuzzleFirstItem(const UInventoryComponent* Bag, FName ItemID)
{
    for (const FInventoryItem& Item : Bag->GetGridItems())
        if (Item.ItemID == ItemID) return Item;
    return FInventoryItem();
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleNoteItemsTest, "Wangyi.Puzzle.NoteItems",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleNoteItemsTest::RunTest(const FString&)
{
    UInventoryComponent* Bag = NewObject<UInventoryComponent>();
    if (!TestNotNull(TEXT("背包组件"), Bag)) return false;
    Bag->Slots.Reset();
    UDataTable* Definitions = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    if (!TestNotNull(TEXT("运行时物品表"), Definitions)) return false;

    TestTrue(TEXT("非法站位没有纸条物品 ID"), URuinsPuzzleSubsystem::MakeNoteItemID(-1).IsNone());
    TestTrue(TEXT("非法站位没有纸条物品 ID"), URuinsPuzzleSubsystem::MakeNoteItemID(4).IsNone());

    TSet<FName> Seen;
    for (int32 Slot = 0; Slot < 4; ++Slot)
    {
        const FName ItemID = URuinsPuzzleSubsystem::MakeNoteItemID(Slot);
        const FString Label = ItemID.ToString();
        TestFalse(*FString::Printf(TEXT("%s 非空"), *Label), ItemID.IsNone());
        const bool bFirstSeen = !Seen.Contains(ItemID);
        Seen.Add(ItemID);
        TestTrue(*FString::Printf(TEXT("%s 唯一"), *Label), bFirstSeen);

        // 1) 没有物品表（容器/背包尚未配表）时走代码静态兜底。
        Bag->ItemTable = nullptr;
        const FItemDefinition* Fallback = Bag->GetDefinition(ItemID);
        if (!TestNotNull(*FString::Printf(TEXT("%s 无表兜底可解析"), *Label), Fallback)) continue;
        // 2) 有正式物品表（表里并没有这张纸条）时仍走静态兜底。
        Bag->ItemTable = Definitions;
        const FItemDefinition* InTable = Bag->GetDefinition(ItemID);
        if (!TestNotNull(*FString::Printf(TEXT("%s 有表也可解析"), *Label), InTable)) continue;

        for (const FItemDefinition* Def : { Fallback, InTable })
        {
            TestEqual(*FString::Printf(TEXT("%s 占格宽 1"), *Label), Def->SizeX, 1);
            TestEqual(*FString::Printf(TEXT("%s 占格高 1"), *Label), Def->SizeY, 1);
            TestEqual(*FString::Printf(TEXT("%s 不可堆叠"), *Label), Def->MaxStackSize, 1);
            TestEqual(*FString::Printf(TEXT("%s 类型为其他"), *Label), Def->Type, EItemType::Other);
            TestEqual(*FString::Printf(TEXT("%s 撤离价值 0"), *Label), Def->ExtractionValue, 0);
            TestFalse(*FString::Printf(TEXT("%s 不可丢弃"), *Label), Def->AllowDrop);
            TestFalse(*FString::Printf(TEXT("%s 不可存保险箱"), *Label), Def->AllowSafe);
            TestFalse(*FString::Printf(TEXT("%s 不可带入遗迹"), *Label), Def->AllowRaid);
            TestEqual(*FString::Printf(TEXT("%s 显示名"), *Label), Def->DisplayName.ToString(), FString(TEXT("密码纸条")));
            TestTrue(*FString::Printf(TEXT("%s 用途说明含自动查看"), *Label), Def->UsageDescription.ToString().Contains(TEXT("自动")));
            TestFalse(*FString::Printf(TEXT("%s 无治疗/体力/使用时长"), *Label),
                Def->HealAmount > 0.f || Def->StaminaAmount > 0.f || Def->UseSeconds > 0.f);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleNoteRevealTest, "Wangyi.Puzzle.NoteItemReveal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleNoteRevealTest::RunTest(const FString&)
{
    URuinsPuzzleSubsystem* Puzzle = NewObject<URuinsPuzzleSubsystem>();
    if (!TestNotNull(TEXT("谜题子系统"), Puzzle)) return false;
    FRandomStream Random(77);
    Puzzle->ResetForRaid(Random);
    const FString Secret = Puzzle->GetSecretCode();
    for (int32 Index = 0; Index < Puzzle->GetNotes().Num(); ++Index)
    {
        const FRuinsPuzzleNote& Note = Puzzle->GetNotes()[Index];
        if (Note.Source == ERuinsPuzzleNoteSource::Chest)
        {
            TestEqual(TEXT("箱源纸条物品 ID 按站位映射"), Note.ItemID, URuinsPuzzleSubsystem::MakeNoteItemID(Note.Slot));
            TestEqual(TEXT("ItemID 反查纸条下标"), Puzzle->FindNoteIndexByItem(Note.ItemID), Index);
        }
        else
        {
            TestTrue(TEXT("怪源仍是世界拾取物，没有物品 ID"), Note.ItemID.IsNone());
        }
    }
    TestEqual(TEXT("非纸条物品反查失败"), Puzzle->FindNoteIndexByItem(TEXT("RuinsShard")), INDEX_NONE);
    TestFalse(TEXT("非纸条物品揭示失败"), Puzzle->RevealNoteByItem(TEXT("RuinsShard")));
    TestFalse(TEXT("空 ItemID 揭示失败"), Puzzle->RevealNoteByItem(NAME_None));

    int32 RevealedChest = 0;
    for (const FRuinsPuzzleNote& Note : Puzzle->GetNotes())
    {
        if (Note.Source != ERuinsPuzzleNoteSource::Chest) continue;
        TestTrue(TEXT("按物品揭示成功"), Puzzle->RevealNoteByItem(Note.ItemID));
        TestEqual(TEXT("揭示的数字与纸条一致"), Puzzle->GetKnownDigit(Note.Slot), int32(Note.Digit - TEXT('0')));
        TestEqual(TEXT("线索串该位与密码一致"), Puzzle->GetClueCode()[Note.Slot], Secret[Note.Slot]);
        TestEqual(TEXT("每揭示一张纸条状态为已拾取"), Puzzle->CountNotes(ERuinsPuzzleNoteSource::Chest, ERuinsPuzzleNoteState::Collected), ++RevealedChest);
        const FString ClueAfterFirst = Puzzle->GetClueCode();
        TestTrue(TEXT("已揭示时再次调用仍返回成功（幂等）"), Puzzle->RevealNoteByItem(Note.ItemID));
        TestEqual(TEXT("重复揭示不改线索"), Puzzle->GetClueCode(), ClueAfterFirst);
        TestEqual(TEXT("重复揭示不重复计数"), Puzzle->CountNotes(ERuinsPuzzleNoteSource::Chest, ERuinsPuzzleNoteState::Collected), RevealedChest);
    }
    TestEqual(TEXT("牌面箱源纸条为 4 张"), RevealedChest, 4);
    TestEqual(TEXT("集齐 4 张箱源物品还原完整密码"), Puzzle->GetClueCode(), Secret);

    // 怪源先揭示同一位置时，再拿对应箱源物品也应幂等：线索不变、物品仍可被消耗。
    FRandomStream Again(78);
    Puzzle->ResetForRaid(Again);
    const TArray<FRuinsPuzzleNote>& Notes = Puzzle->GetNotes();
    int32 MonsterIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Notes.Num(); ++Index)
        if (Notes[Index].Source == ERuinsPuzzleNoteSource::Monster && Notes[Index].Slot == 0) { MonsterIndex = Index; break; }
    TestTrue(TEXT("找到 0 号位怪源纸条"), MonsterIndex != INDEX_NONE);
    if (MonsterIndex == INDEX_NONE) return false;
    TestTrue(TEXT("怪源纸条没有物品 ID"), Notes[MonsterIndex].ItemID.IsNone());
    TestEqual(TEXT("按空物品 ID 查不到怪源纸条"), Puzzle->FindNoteIndexByItem(Notes[MonsterIndex].ItemID), INDEX_NONE);
    TestTrue(TEXT("直接揭示怪源纸条"), Puzzle->RevealNote(MonsterIndex));
    const FString ClueBefore = Puzzle->GetClueCode();
    TestTrue(TEXT("同位置箱源物品按物品揭示仍成功"), Puzzle->RevealNoteByItem(URuinsPuzzleSubsystem::MakeNoteItemID(0)));
    TestEqual(TEXT("同位置线索不变"), Puzzle->GetClueCode(), ClueBefore);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleNoteAutoConsumeTest, "Wangyi.Puzzle.NoteAutoConsume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleNoteAutoConsumeTest::RunTest(const FString&)
{
    URuinsPuzzleSubsystem* Puzzle = NewObject<URuinsPuzzleSubsystem>();
    if (!TestNotNull(TEXT("谜题子系统"), Puzzle)) return false;
    FRandomStream Random(88);
    Puzzle->ResetForRaid(Random);
    UInventoryComponent* Bag = NewObject<UInventoryComponent>();
    if (!TestNotNull(TEXT("背包组件"), Bag)) return false;
    Bag->Slots.Reset();

    // 非纸条物品不能被自动消耗逻辑吞掉。
    TestEqual(TEXT("放入普通物品"), Bag->ReceiveLoot(TEXT("RuinsShard"), 1), 1);
    const FInventoryItem Shard = PuzzleFirstItem(Bag, TEXT("RuinsShard"));
    int32 OutIndex = INDEX_NONE;
    TestFalse(TEXT("普通物品不消耗"), Puzzle->ConsumeNoteItem(Bag, Shard.UID, OutIndex));
    TestEqual(TEXT("普通物品仍在背包"), Bag->GetGridItems().Num(), 1);
    TestEqual(TEXT("消耗失败不写入纸条下标"), OutIndex, INDEX_NONE);
    Bag->LoadContents({});

    int32 ConsumedNotes = 0;
    for (int32 Index = 0; Index < Puzzle->GetNotes().Num(); ++Index)
    {
        const FRuinsPuzzleNote& Note = Puzzle->GetNotes()[Index];
        if (Note.Source != ERuinsPuzzleNoteSource::Chest) continue;
        TestEqual(*FString::Printf(TEXT("放入纸条物品 %s"), *Note.ItemID.ToString()), Bag->ReceiveLoot(Note.ItemID, 1), 1);
        const FInventoryItem Item = PuzzleFirstItem(Bag, Note.ItemID);
        OutIndex = INDEX_NONE;
        TestTrue(*FString::Printf(TEXT("纸条物品 %s 自动消耗成功"), *Note.ItemID.ToString()),
            Puzzle->ConsumeNoteItem(Bag, Item.UID, OutIndex));
        TestEqual(TEXT("返回对应纸条下标"), OutIndex, Index);
        TestTrue(TEXT("纸条已从背包移除、不占格"), Bag->GetGridItems().IsEmpty());
        TestEqual(TEXT("消耗后线索已计入"), Puzzle->GetKnownDigit(Note.Slot), int32(Note.Digit - TEXT('0')));
        TestEqual(TEXT("该纸条状态为已拾取"), Note.State, ERuinsPuzzleNoteState::Collected);
        ++ConsumedNotes;
        // 同一 UID 再消耗一次必须失败，不能重复发线索/重复通知。
        int32 Again = INDEX_NONE;
        TestFalse(TEXT("同一张纸条不能重复消耗"), Puzzle->ConsumeNoteItem(Bag, Item.UID, Again));
        TestEqual(TEXT("重复消耗不返回下标"), Again, INDEX_NONE);
    }
    TestEqual(TEXT("4 张箱源纸条全部自动消耗"), ConsumedNotes, 4);
    TestEqual(TEXT("线索集齐可还原完整密码"), Puzzle->GetClueCode(), Puzzle->GetSecretCode());
    return true;
}

#endif
