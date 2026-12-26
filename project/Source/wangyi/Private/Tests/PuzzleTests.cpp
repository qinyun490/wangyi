// 系统：测试 / 职责：关卡解密密码箱与密码纸条的纯逻辑回归——密码/8 张纸条分配、线索聚合、三次尝试与锁死、取消未提交不消耗、奖励清单可装入 / 信号：无 / 方法：Wangyi.Puzzle.* / 依赖：URuinsPuzzleSubsystem, ARuinsCryptexChest, URaidLootSettings, UInventoryComponent
// 挂载场景：UE 自动化测试（EditorContext + EngineFilter），无头可跑；世界生成/UI 由 90 秒无头与真机复核

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"

namespace
{
bool PuzzleIsFourDigits(const FString& Code)
{
    if (Code.Len() != URuinsPuzzleSubsystem::CodeLength) return false;
    for (const TCHAR Ch : Code)
        if (Ch < TEXT('0') || Ch > TEXT('9')) return false;
    return true;
}

FString PuzzleWrongCode(const FString& Code)
{
    FString Out = Code;
    Out[0] = Out[0] == TEXT('0') ? TEXT('1') : TEXT('0');
    return Out;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleCodeNotesTest, "Wangyi.Puzzle.CodeAndNotes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleCodeNotesTest::RunTest(const FString&)
{
    URuinsPuzzleSubsystem* Puzzle = NewObject<URuinsPuzzleSubsystem>();
    if (!TestNotNull(TEXT("谜题子系统可脱离世界创建"), Puzzle)) return false;
    TSet<FString> DistinctCodes;
    for (int32 Seed = 1; Seed <= 32; ++Seed)
    {
        FRandomStream Random(Seed);
        Puzzle->ResetForRaid(Random);
        const FString Code = Puzzle->GetSecretCode();
        TestEqual(TEXT("密码正好 4 位"), Code.Len(), URuinsPuzzleSubsystem::CodeLength);
        TestTrue(TEXT("每一位都是 0-9"), PuzzleIsFourDigits(Code));
        DistinctCodes.Add(Code);
        TestEqual(TEXT("一次 raid 正好 8 张纸条"), Puzzle->GetNotes().Num(), 8);
        TestEqual(TEXT("箱源 4 张未生成"), Puzzle->CountNotes(ERuinsPuzzleNoteSource::Chest, ERuinsPuzzleNoteState::Pending), 4);
        TestEqual(TEXT("怪源 4 张未生成"), Puzzle->CountNotes(ERuinsPuzzleNoteSource::Monster, ERuinsPuzzleNoteState::Pending), 4);
        int32 PerSlot[4] = { 0, 0, 0, 0 };
        int32 PerSource[2][4] = {};
        bool bNotesValid = true;
        for (const FRuinsPuzzleNote& Note : Puzzle->GetNotes())
        {
            if (Note.Slot < 0 || Note.Slot >= 4) { bNotesValid = false; continue; }
            ++PerSlot[Note.Slot];
            ++PerSource[Note.Source == ERuinsPuzzleNoteSource::Chest ? 0 : 1][Note.Slot];
            if (Note.Digit != Code[Note.Slot]) bNotesValid = false;
            if (Note.State != ERuinsPuzzleNoteState::Pending) bNotesValid = false;
        }
        TestTrue(TEXT("纸条位/数字与密码一致且初始待生成"), bNotesValid);
        for (int32 Slot = 0; Slot < 4; ++Slot)
        {
            TestEqual(TEXT("每个位置正好 2 张"), PerSlot[Slot], 2);
            TestEqual(TEXT("每个位置箱源 1 张"), PerSource[0][Slot], 1);
            TestEqual(TEXT("每个位置怪源 1 张"), PerSource[1][Slot], 1);
            TestEqual(TEXT("初始该位未知"), Puzzle->GetKnownDigit(Slot), -1);
        }
        TestEqual(TEXT("初始线索全为下划线"), Puzzle->GetClueCode(), FString(TEXT("____")));
        TestEqual(TEXT("初始尝试次数 0"), Puzzle->GetAttemptsUsed(), 0);
        TestEqual(TEXT("初始剩余 3 次"), Puzzle->GetRemainingAttempts(), 3);
        TestFalse(TEXT("初始未锁死"), Puzzle->IsLocked());
        TestFalse(TEXT("初始未打开"), Puzzle->IsOpened());
        TestEqual(TEXT("初始状态行"), Puzzle->GetStatusText(), FString(TEXT("剩余尝试次数：3 / 3")));
    }
    TestTrue(TEXT("不同随机种子得到不同密码（非固定码）"), DistinctCodes.Num() > 8);

    // 单独 GenerateCode 也能得到合法四位密码。
    URuinsPuzzleSubsystem* CodeOnly = NewObject<URuinsPuzzleSubsystem>();
    FRandomStream Random(777);
    CodeOnly->GenerateCode(Random);
    TestTrue(TEXT("GenerateCode 生成合法密码"), PuzzleIsFourDigits(CodeOnly->GetSecretCode()));
    TestTrue(TEXT("GenerateCode 后逻辑就绪"), CodeOnly->IsLogicReady());
    TestTrue(TEXT("GenerateCode 不生成纸条"), CodeOnly->GetNotes().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleClueTest, "Wangyi.Puzzle.Clues",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleClueTest::RunTest(const FString&)
{
    URuinsPuzzleSubsystem* Puzzle = NewObject<URuinsPuzzleSubsystem>();
    if (!TestNotNull(TEXT("谜题子系统"), Puzzle)) return false;

    // 集齐箱源 4 张：线索拼出完整密码，用线索串提交即正确（任一来源都够推全密码）。
    FRandomStream Random(11);
    Puzzle->ResetForRaid(Random);
    const FString Secret = Puzzle->GetSecretCode();
    TestFalse(TEXT("空线索不能还原密码"), Puzzle->IsCodeFullyKnown());
    FString ExpectedClue(TEXT("____"));
    for (int32 Index = 0; Index < Puzzle->GetNotes().Num(); ++Index)
    {
        const FRuinsPuzzleNote& Note = Puzzle->GetNotes()[Index];
        if (Note.Source != ERuinsPuzzleNoteSource::Chest) continue;
        TestTrue(TEXT("箱源纸条可揭示"), Puzzle->RevealNote(Index));
        TestEqual(TEXT("揭示后该位已知"), Puzzle->GetKnownDigit(Note.Slot), int32(Note.Digit - TEXT('0')));
        ExpectedClue[Note.Slot] = Secret[Note.Slot];
        TestEqual(TEXT("线索逐位揭示、未知位仍是下划线"), Puzzle->GetClueCode(), ExpectedClue);
        TestFalse(TEXT("同一张纸条不能重复揭示"), Puzzle->RevealNote(Index));
    }
    TestEqual(TEXT("集齐箱源 4 张得到完整密码"), Puzzle->GetClueCode(), Secret);
    TestTrue(TEXT("线索完整"), Puzzle->IsCodeFullyKnown());
    TestEqual(TEXT("用线索还原的密码可打开"), Puzzle->SubmitCode(Puzzle->GetClueCode()), ERuinsPuzzleCodeResult::Correct);
    TestTrue(TEXT("提交后已打开"), Puzzle->IsOpened());

    // 集齐怪源 4 张同样足够。
    FRandomStream Random2(22);
    Puzzle->ResetForRaid(Random2);
    const FString Secret2 = Puzzle->GetSecretCode();
    for (int32 Index = 0; Index < Puzzle->GetNotes().Num(); ++Index)
        if (Puzzle->GetNotes()[Index].Source == ERuinsPuzzleNoteSource::Monster)
            TestTrue(TEXT("怪源纸条可揭示"), Puzzle->RevealNote(Index));
    TestEqual(TEXT("集齐怪源 4 张得到完整密码"), Puzzle->GetClueCode(), Secret2);
    TestEqual(TEXT("怪源线索同样可打开"), Puzzle->SubmitCode(Puzzle->GetClueCode()), ERuinsPuzzleCodeResult::Correct);

    // 混源也没有问题：每个位揭示一次即可；非法下标不得改变线索。
    FRandomStream Random3(33);
    Puzzle->ResetForRaid(Random3);
    const FString Secret3 = Puzzle->GetSecretCode();
    TestFalse(TEXT("非法负下标"), Puzzle->RevealNote(-1));
    TestFalse(TEXT("非法越界下标"), Puzzle->RevealNote(8));
    TestEqual(TEXT("非法揭示不写入线索"), Puzzle->GetClueCode(), FString(TEXT("____")));
    for (int32 Slot = 0; Slot < 4; ++Slot)
    {
        const ERuinsPuzzleNoteSource Source = (Slot % 2 == 0) ? ERuinsPuzzleNoteSource::Monster : ERuinsPuzzleNoteSource::Chest;
        for (int32 Index = 0; Index < Puzzle->GetNotes().Num(); ++Index)
            if (Puzzle->GetNotes()[Index].Slot == Slot && Puzzle->GetNotes()[Index].Source == Source)
                TestTrue(TEXT("混源纸条可揭示"), Puzzle->RevealNote(Index));
    }
    TestEqual(TEXT("混源 4 张也还原完整密码"), Puzzle->GetClueCode(), Secret3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleAttemptTest, "Wangyi.Puzzle.Attempts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleAttemptTest::RunTest(const FString&)
{
    URuinsPuzzleSubsystem* Puzzle = NewObject<URuinsPuzzleSubsystem>();
    if (!TestNotNull(TEXT("谜题子系统"), Puzzle)) return false;

    // 输入缓冲 / 取消 / 未提交：都不应消耗尝试次数。
    FRandomStream Random(101);
    Puzzle->ResetForRaid(Random);
    const FString Secret = Puzzle->GetSecretCode();
    FRuinsPasswordEntry Entry;
    TestTrue(TEXT("追加数字"), Entry.Append(1));
    TestTrue(TEXT("追加数字"), Entry.Append(2));
    TestTrue(TEXT("追加数字"), Entry.Append(3));
    TestTrue(TEXT("追加数字"), Entry.Append(4));
    TestFalse(TEXT("最多 4 位"), Entry.Append(5));
    TestEqual(TEXT("输入满 4 位"), Entry.Digits, FString(TEXT("1234")));
    TestTrue(TEXT("退格"), Entry.Backspace());
    TestEqual(TEXT("退格后 3 位"), Entry.Digits.Len(), 3);
    TestFalse(TEXT("不足 4 位不提交"), Entry.IsComplete());
    Entry.Clear();
    TestTrue(TEXT("清空/取消后仍可输入"), Puzzle->CanEnterCode());
    TestEqual(TEXT("未提交不消耗次数"), Puzzle->GetAttemptsUsed(), 0);
    TestEqual(TEXT("未提交仍是 3 次"), Puzzle->GetRemainingAttempts(), 3);
    TestFalse(TEXT("未提交未锁死"), Puzzle->IsLocked());

    // 非法输入不消耗次数。
    TestEqual(TEXT("不足 4 位无效"), Puzzle->SubmitCode(TEXT("123")), ERuinsPuzzleCodeResult::Invalid);
    TestEqual(TEXT("含非数字无效"), Puzzle->SubmitCode(TEXT("12a4")), ERuinsPuzzleCodeResult::Invalid);
    TestEqual(TEXT("空串无效"), Puzzle->SubmitCode(FString()), ERuinsPuzzleCodeResult::Invalid);
    TestEqual(TEXT("无效输入不消耗次数"), Puzzle->GetAttemptsUsed(), 0);

    // 错 1 次、错 2 次仍可继续；第 3 次正确应打开而不是锁死。
    const FString Wrong = PuzzleWrongCode(Secret);
    TestEqual(TEXT("第 1 次错误"), Puzzle->SubmitCode(Wrong), ERuinsPuzzleCodeResult::Wrong);
    TestEqual(TEXT("已用 1 次"), Puzzle->GetAttemptsUsed(), 1);
    TestEqual(TEXT("剩余 2 次"), Puzzle->GetRemainingAttempts(), 2);
    TestEqual(TEXT("错 1 次状态行"), Puzzle->GetStatusText(), FString(TEXT("剩余尝试次数：2 / 3")));
    TestTrue(TEXT("错 1 次仍可输入"), Puzzle->CanEnterCode());
    TestEqual(TEXT("第 2 次错误"), Puzzle->SubmitCode(Wrong), ERuinsPuzzleCodeResult::Wrong);
    TestEqual(TEXT("已用 2 次"), Puzzle->GetAttemptsUsed(), 2);
    TestEqual(TEXT("剩余 1 次"), Puzzle->GetRemainingAttempts(), 1);
    TestFalse(TEXT("错 2 次未锁死"), Puzzle->IsLocked());
    TestTrue(TEXT("错 2 次仍可输入"), Puzzle->CanEnterCode());
    TestEqual(TEXT("第 3 次正确"), Puzzle->SubmitCode(Secret), ERuinsPuzzleCodeResult::Correct);
    TestTrue(TEXT("第 3 次正确已打开"), Puzzle->IsOpened());
    TestFalse(TEXT("第 3 次正确不锁死"), Puzzle->IsLocked());
    TestEqual(TEXT("第 3 次正确仍只算用了 2 次"), Puzzle->GetAttemptsUsed(), 2);
    TestTrue(TEXT("打开后状态行"), Puzzle->GetStatusText().Contains(TEXT("已打开")));
    TestEqual(TEXT("打开后再提交返回已打开"), Puzzle->SubmitCode(Secret), ERuinsPuzzleCodeResult::AlreadyOpen);
    TestEqual(TEXT("打开后错码也不锁死"), Puzzle->SubmitCode(Wrong), ERuinsPuzzleCodeResult::AlreadyOpen);
    TestFalse(TEXT("打开后不锁死"), Puzzle->IsLocked());

    // 一次正确即打开。
    FRandomStream Random2(202);
    Puzzle->ResetForRaid(Random2);
    TestEqual(TEXT("第一次就正确"), Puzzle->SubmitCode(Puzzle->GetSecretCode()), ERuinsPuzzleCodeResult::Correct);
    TestTrue(TEXT("直接打开"), Puzzle->IsOpened());
    TestEqual(TEXT("一次正确不消耗错误次数"), Puzzle->GetAttemptsUsed(), 0);

    // 三次全错：第 3 次即锁死；之后正确码也拒绝且状态提示锁死。
    FRandomStream Random3(303);
    Puzzle->ResetForRaid(Random3);
    const FString Secret3 = Puzzle->GetSecretCode();
    const FString Wrong3 = PuzzleWrongCode(Secret3);
    TestEqual(TEXT("错 1"), Puzzle->SubmitCode(Wrong3), ERuinsPuzzleCodeResult::Wrong);
    TestEqual(TEXT("错 2"), Puzzle->SubmitCode(Wrong3), ERuinsPuzzleCodeResult::Wrong);
    TestFalse(TEXT("两错未锁死"), Puzzle->IsLocked());
    TestEqual(TEXT("错 3 即锁死"), Puzzle->SubmitCode(Wrong3), ERuinsPuzzleCodeResult::Locked);
    TestTrue(TEXT("锁死标记"), Puzzle->IsLocked());
    TestFalse(TEXT("锁死未打开"), Puzzle->IsOpened());
    TestEqual(TEXT("剩余 0 次"), Puzzle->GetRemainingAttempts(), 0);
    TestEqual(TEXT("锁死后状态行"), Puzzle->GetStatusText(), FString(TEXT("已锁死")));
    TestFalse(TEXT("锁死后不可输入"), Puzzle->CanEnterCode());
    TestEqual(TEXT("锁死后正确码也拒绝"), Puzzle->SubmitCode(Secret3), ERuinsPuzzleCodeResult::Locked);
    TestFalse(TEXT("锁死后仍未打开"), Puzzle->IsOpened());
    TestEqual(TEXT("锁死后次数不再增加"), Puzzle->GetAttemptsUsed(), 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPuzzleRewardTest, "Wangyi.Puzzle.Rewards",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPuzzleRewardTest::RunTest(const FString&)
{
    UDataTable* Definitions = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    if (!TestNotNull(TEXT("运行物品表"), Definitions)) return false;
    const TArray<FRuinsRewardStack>& Stacks = ARuinsCryptexChest::GetRewardStacks();
    TestTrue(TEXT("奖励清单非空"), Stacks.Num() >= 8);
    UInventoryComponent* Vault = NewObject<UInventoryComponent>();
    Vault->ItemTable = Definitions;
    Vault->Slots.Reset();
    Vault->GridWidth = ARuinsCryptexChest::RewardWidth;
    Vault->GridHeight = ARuinsCryptexChest::RewardHeight;
    int32 Requested = 0, Placed = 0;
    TSet<FName> Seen;
    for (const FRuinsRewardStack& Stack : Stacks)
    {
        const FItemDefinition* Def = Vault->GetDefinition(Stack.Item);
        if (!TestNotNull(*FString::Printf(TEXT("奖励物品在表内：%s"), *Stack.Item.ToString()), Def)) return false;
        TestTrue(TEXT("奖励数量为正且不超过一摞上限"), Stack.Count > 0 && Stack.Count <= FMath::Max(1, Def->MaxStackSize));
        TestTrue(TEXT("奖励物品不重复"), !Seen.Contains(Stack.Item));
        Seen.Add(Stack.Item);
        Requested += Stack.Count;
        // 与 AExtractionChest::OpenWithReward 相同的装入方式与顺序。
        const int32 Got = Vault->ReceiveLoot(Stack.Item, Stack.Count);
        Placed += Got;
        TestEqual(*FString::Printf(TEXT("奖励 %s x%d 全部装入（定义 %dx%d，堆叠上限 %d，%dx%d 容器）"),
            *Stack.Item.ToString(), Stack.Count, Def->SizeX, Def->SizeY, Def->MaxStackSize,
            ARuinsCryptexChest::RewardWidth, ARuinsCryptexChest::RewardHeight), Got, Stack.Count);
    }
    TestEqual(TEXT("奖励全部装入 6x7 容器（按清单顺序）"), Placed, Requested);
    int32 UsedCells = 0;
    for (const FInventoryItem& Item : Vault->GetGridItems())
    {
        const FItemDefinition* Def = Vault->GetDefinition(Item.ItemID);
        if (!Def) continue;
        UsedCells += Def->SizeX * Def->SizeY;
    }
    TestTrue(TEXT("奖励占格不超过容器容量"), UsedCells > 0 && UsedCells <= ARuinsCryptexChest::RewardWidth * ARuinsCryptexChest::RewardHeight);
    TestTrue(TEXT("奖励是丰厚组合（含史诗装备 + 首领核心 + 消耗品 + 遗物）"),
        Seen.Contains(TEXT("SunMaul")) && Seen.Contains(TEXT("WardenPlate")) && Seen.Contains(TEXT("CrownVisor"))
        && Seen.Contains(TEXT("H01RoyalCore")) && Seen.Contains(TEXT("AltarCrystal"))
        && Seen.Contains(TEXT("FieldKit")) && Seen.Contains(TEXT("FocusTonic")) && Seen.Contains(TEXT("MistPearl")));
    return true;
}

#endif
