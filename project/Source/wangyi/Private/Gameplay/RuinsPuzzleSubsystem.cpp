// 系统：关卡解密 / 职责：谜题纯逻辑——4 位密码生成、8 张纸条分配、尝试/锁死/打开状态机、线索聚合与日志 / 信号：无 / 方法：见头文件 / 依赖：URuinsPuzzleSubsystem, FRandomStream
// 挂载场景：随 URuinsPuzzleSubsystem 编译；世界侧生成/钩子见 RuinsPuzzleWorld.cpp

#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/World.h"

static TAutoConsoleVariable<int32> CVarRuinsPuzzleDebugCode(
    TEXT("Ruins.Puzzle.DebugCode"), 0,
    TEXT(">0 时在日志打印谜题明文密码（仅调试；默认关闭，正式日志不出现密码）"));

URuinsPuzzleSubsystem* URuinsPuzzleSubsystem::Get(const UObject* WorldContext)
{
    return WorldContext && WorldContext->GetWorld()
        ? WorldContext->GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>() : nullptr;
}

void URuinsPuzzleSubsystem::GenerateCode(FRandomStream& Random)
{
    SecretCode.Reset(CodeLength);
    for (int32 Index = 0; Index < CodeLength; ++Index)
        SecretCode.AppendChar(TCHAR('0' + Random.RandRange(0, 9)));
    bCodeReady = true;
}

void URuinsPuzzleSubsystem::ResetForRaid(FRandomStream& Random)
{
    AttemptsUsed = 0;
    bLocked = false;
    bOpened = false;
    KnownDigits.Init(-1, CodeLength);
    GenerateCode(Random);
    Notes.Reset();
    // 每个位置两张：箱源一张、怪源一张；数字相同。两组各自洗牌，决定掉落/绑定的先后顺序。
    TArray<FRuinsPuzzleNote> ChestNotes;
    TArray<FRuinsPuzzleNote> MonsterNotes;
    for (int32 Slot = 0; Slot < CodeLength; ++Slot)
    {
        FRuinsPuzzleNote Note;
        Note.Slot = Slot;
        Note.Digit = SecretCode[Slot];
        Note.Source = ERuinsPuzzleNoteSource::Chest;
        Note.ItemID = MakeNoteItemID(Slot);
        ChestNotes.Add(Note);
        Note.Source = ERuinsPuzzleNoteSource::Monster;
        Note.ItemID = NAME_None;
        MonsterNotes.Add(Note);
    }
    auto Shuffle = [&Random](TArray<FRuinsPuzzleNote>& Items)
    {
        for (int32 Index = Items.Num() - 1; Index > 0; --Index)
            Items.Swap(Index, Random.RandRange(0, Index));
    };
    Shuffle(ChestNotes);
    Shuffle(MonsterNotes);
    Notes.Append(ChestNotes);
    Notes.Append(MonsterNotes);
    if (CVarRuinsPuzzleDebugCode.GetValueOnGameThread() > 0)
        UE_LOG(LogTemp, Display, TEXT("[Puzzle][Debug] 明文密码=%s（Ruins.Puzzle.DebugCode 已开启）"), *SecretCode);
}

ERuinsPuzzleCodeResult URuinsPuzzleSubsystem::SubmitCode(const FString& Input)
{
    if (!bCodeReady || SecretCode.Len() != CodeLength) return ERuinsPuzzleCodeResult::Invalid;
    if (bOpened) return ERuinsPuzzleCodeResult::AlreadyOpen;
    if (bLocked) return ERuinsPuzzleCodeResult::Locked;
    if (Input.Len() != CodeLength) return ERuinsPuzzleCodeResult::Invalid;
    for (const TCHAR Ch : Input)
        if (Ch < TEXT('0') || Ch > TEXT('9')) return ERuinsPuzzleCodeResult::Invalid;
    if (Input == SecretCode)
    {
        bOpened = true;
        UE_LOG(LogTemp, Display, TEXT("[Puzzle] 密码正确：密码箱已解锁（已用尝试 %d / %d）"),
            AttemptsUsed, MaxAttempts);
        return ERuinsPuzzleCodeResult::Correct;
    }
    return RegisterWrongAttempt();
}

ERuinsPuzzleCodeResult URuinsPuzzleSubsystem::RegisterWrongAttempt()
{
    ++AttemptsUsed;
    if (AttemptsUsed >= MaxAttempts)
    {
        bLocked = true;
        UE_LOG(LogTemp, Display, TEXT("[Puzzle] 密码错误达到上限（%d / %d）：密码箱永久锁死"), AttemptsUsed, MaxAttempts);
        return ERuinsPuzzleCodeResult::Locked;
    }
    UE_LOG(LogTemp, Display, TEXT("[Puzzle] 密码错误：已用尝试 %d / %d，仍可继续输入"), AttemptsUsed, MaxAttempts);
    return ERuinsPuzzleCodeResult::Wrong;
}

bool URuinsPuzzleSubsystem::RevealNote(int32 NoteIndex)
{
    if (!Notes.IsValidIndex(NoteIndex)) return false;
    FRuinsPuzzleNote& Note = Notes[NoteIndex];
    if (Note.State == ERuinsPuzzleNoteState::Collected) return false;
    if (KnownDigits.Num() != CodeLength) KnownDigits.Init(-1, CodeLength);
    KnownDigits[Note.Slot] = int32(Note.Digit - TEXT('0'));
    Note.State = ERuinsPuzzleNoteState::Collected;
    return true;
}

FName URuinsPuzzleSubsystem::MakeNoteItemID(int32 Slot)
{
    return Slot >= 0 && Slot < CodeLength
        ? FName(*FString::Printf(TEXT("PuzzleNote%d"), Slot + 1)) : NAME_None;
}

int32 URuinsPuzzleSubsystem::FindNoteIndexByItem(FName ItemID) const
{
    if (ItemID.IsNone()) return INDEX_NONE;
    for (int32 Index = 0; Index < Notes.Num(); ++Index)
        if (Notes[Index].ItemID == ItemID) return Index;
    return INDEX_NONE;
}

bool URuinsPuzzleSubsystem::RevealNoteByItem(FName ItemID)
{
    const int32 Index = FindNoteIndexByItem(ItemID);
    if (Index == INDEX_NONE) return false;
    // RevealNote 对已拾取的纸条返回 false；这里把“线索已经知道”视为幂等成功。
    RevealNote(Index);
    return GetKnownDigit(Notes[Index].Slot) >= 0;
}

bool URuinsPuzzleSubsystem::ConsumeNoteItem(UInventoryComponent* Inventory, int32 UID, int32& OutNoteIndex)
{
    OutNoteIndex = INDEX_NONE;
    if (!Inventory) return false;
    FInventoryItem Item;
    if (!Inventory->FindItem(UID, Item)) return false;
    const int32 Index = FindNoteIndexByItem(Item.ItemID);
    if (Index == INDEX_NONE) return false;
    // 先记线索再消耗；消耗失败时物品仍在背包，下一次 Tick 会重试且不会重复发提示。
    if (!RevealNoteByItem(Item.ItemID)) return false;
    if (!Inventory->ConsumeOne(Item.ItemID, Item.UID)) return false;
    OutNoteIndex = Index;
    return true;
}

FString URuinsPuzzleSubsystem::GetClueCode() const
{
    FString Out;
    for (int32 Slot = 0; Slot < CodeLength; ++Slot)
    {
        const int32 Digit = GetKnownDigit(Slot);
        Out.AppendChar(Digit >= 0 && Digit <= 9 ? TCHAR('0' + Digit) : TEXT('_'));
    }
    return Out;
}

bool URuinsPuzzleSubsystem::IsCodeFullyKnown() const
{
    for (int32 Slot = 0; Slot < CodeLength; ++Slot)
        if (GetKnownDigit(Slot) < 0) return false;
    return true;
}

int32 URuinsPuzzleSubsystem::GetKnownDigit(int32 Slot) const
{
    return KnownDigits.IsValidIndex(Slot) ? KnownDigits[Slot] : -1;
}

int32 URuinsPuzzleSubsystem::GetNoteSlot(int32 NoteIndex) const
{
    return Notes.IsValidIndex(NoteIndex) ? Notes[NoteIndex].Slot : -1;
}

int32 URuinsPuzzleSubsystem::CountNotes(ERuinsPuzzleNoteSource Source, ERuinsPuzzleNoteState State) const
{
    int32 Count = 0;
    for (const FRuinsPuzzleNote& Note : Notes)
        if (Note.Source == Source && Note.State == State) ++Count;
    return Count;
}

int32 URuinsPuzzleSubsystem::GetPendingMonsterNotes() const
{
    return CountNotes(ERuinsPuzzleNoteSource::Monster, ERuinsPuzzleNoteState::Pending);
}

FString URuinsPuzzleSubsystem::GetStatusText() const
{
    if (bLocked) return TEXT("已锁死");
    if (bOpened) return TEXT("密码箱已打开");
    if (!bCodeReady) return TEXT("谜题尚未初始化");
    return FString::Printf(TEXT("剩余尝试次数：%d / %d"), GetRemainingAttempts(), MaxAttempts);
}
