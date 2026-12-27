// 系统：关卡解密 / 职责：一次 raid 一套的密码箱谜题——随机 4 位密码、8 张线索纸条（每位 2 张：箱 1 怪 1）、3 次尝试与永久锁死、地图中心密码箱与纸条生成、纸条物品按 ItemID 揭示 / 信号：无 / 方法：Get, GenerateCode, ResetForRaid, SubmitCode, RevealNote, RevealNoteByItem, ConsumeNoteItem, GetClueCode, GetStatusText, EnsureInitialized, NotifyEnemyDied, CollectNote / 依赖：UWorldSubsystem, ARuinsCryptexChest, ARuinsPasswordNote, AExtractionChest, ARuinsMapCharacter, UInventoryComponent
// 挂载场景：L_Ruins_v009 raid；ARuinsMapGameMode::Tick 每秒调用 EnsureInitialized，怪物死亡与纸条交互时调用对应入口
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Math/RandomStream.h"
#include "RuinsPuzzleSubsystem.generated.h"

class AExtractionChest;
class ARuinsCryptexChest;
class ARuinsMapCharacter;
class ARuinsPasswordNote;
class UInventoryComponent;

UENUM(meta=(DisplayName="密码纸条来源"))
enum class ERuinsPuzzleNoteSource : uint8
{
    Chest UMETA(DisplayName="地图箱子"),
    Monster UMETA(DisplayName="怪物掉落")
};

UENUM(meta=(DisplayName="密码纸条状态"))
enum class ERuinsPuzzleNoteState : uint8
{
    Pending UMETA(DisplayName="未生成"),
    Spawned UMETA(DisplayName="已生成"),
    Collected UMETA(DisplayName="已拾取")
};

UENUM(meta=(DisplayName="密码提交结果"))
enum class ERuinsPuzzleCodeResult : uint8
{
    Correct UMETA(DisplayName="正确"),
    Wrong UMETA(DisplayName="错误"),
    Locked UMETA(DisplayName="已锁死"),
    AlreadyOpen UMETA(DisplayName="已打开"),
    Invalid UMETA(DisplayName="无效输入")
};

/** 一张密码纸条：揭示第 Slot 位（0 起）的密码；同一位置一定有箱、怪各一张且数字相同。 */
struct FRuinsPuzzleNote
{
    int32 Slot = 0;
    TCHAR Digit = TEXT('0');
    ERuinsPuzzleNoteSource Source = ERuinsPuzzleNoteSource::Chest;
    ERuinsPuzzleNoteState State = ERuinsPuzzleNoteState::Pending;
    TWeakObjectPtr<ARuinsPasswordNote> Actor;
    FString Host;
    /** 箱源纸条对应的背包物品 ID（PuzzleNote1..4，按 Slot 对应）；怪源纸条仍用世界拾取物，为空。 */
    FName ItemID = NAME_None;
};

/** 输入面板的 4 位数字缓冲：追加/退格/清空都只是 UI 状态，与尝试次数无关。 */
struct FRuinsPasswordEntry
{
    FString Digits;
    bool Append(int32 Digit)
    {
        if (Digits.Len() >= 4 || Digit < 0 || Digit > 9) return false;
        Digits.AppendChar(TCHAR('0' + Digit));
        return true;
    }
    bool Backspace()
    {
        if (Digits.IsEmpty()) return false;
        Digits.LeftChopInline(1);
        return true;
    }
    void Clear() { Digits.Reset(); }
    bool IsComplete() const { return Digits.Len() == 4; }
};

UCLASS(meta=(DisplayName="关卡密码谜题"))
class WANGYI_API URuinsPuzzleSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static constexpr int32 CodeLength = 4;
    static constexpr int32 MaxAttempts = 3;
    static constexpr int32 NotesPerSource = 4;

    /** 从任意世界上下文取本世界子系统；无世界返回空。 */
    static URuinsPuzzleSubsystem* Get(const UObject* WorldContext);

    // ==== 纯逻辑（可脱离世界单测）：密码 / 纸条 / 尝试与锁死 ====
    void GenerateCode(FRandomStream& Random);
    void ResetForRaid(FRandomStream& Random);
    ERuinsPuzzleCodeResult SubmitCode(const FString& Input);
    bool RevealNote(int32 NoteIndex);
    /** 第 Slot 位箱源纸条的物品 ID（PuzzleNote1..4）；非法位返回 None。 */
    static FName MakeNoteItemID(int32 Slot);
    /** 按纸条物品 ID 找纸条下标（只匹配箱源纸条）；找不到返回 INDEX_NONE。 */
    int32 FindNoteIndexByItem(FName ItemID) const;
    /** 按纸条物品 ID 揭示线索；已揭示时幂等（仍返回 true）。非纸条物品返回 false。 */
    bool RevealNoteByItem(FName ItemID);
    /** 把玩家背包里的一张纸条物品计入线索并消耗；成功返回 true，OutNoteIndex 为纸条下标。 */
    bool ConsumeNoteItem(UInventoryComponent* Inventory, int32 UID, int32& OutNoteIndex);
    FString GetClueCode() const;
    bool IsCodeFullyKnown() const;
    int32 GetKnownDigit(int32 Slot) const;
    const FString& GetSecretCode() const { return SecretCode; }
    const TArray<FRuinsPuzzleNote>& GetNotes() const { return Notes; }
    int32 GetNoteSlot(int32 NoteIndex) const;
    int32 CountNotes(ERuinsPuzzleNoteSource Source, ERuinsPuzzleNoteState State) const;
    int32 GetPendingMonsterNotes() const;
    int32 GetAttemptsUsed() const { return AttemptsUsed; }
    int32 GetRemainingAttempts() const { return FMath::Max(0, MaxAttempts - AttemptsUsed); }
    bool IsLocked() const { return bLocked; }
    bool IsOpened() const { return bOpened; }
    bool CanEnterCode() const { return bCodeReady && !bLocked && !bOpened && SecretCode.Len() == CodeLength; }
    bool IsLogicReady() const { return bCodeReady; }
    /** 面板状态行：剩余尝试次数 / 已锁死 / 密码箱已打开。 */
    FString GetStatusText() const;

    // ==== 世界流程：初始化、纸条生成/收集 ====
    /** 幂等；等地图容器加载（宽限后仍无容器则退化补位），生成密码箱/箱源纸条，怪源纸条留给怪物死亡。 */
    bool EnsureInitialized();
    bool IsInitialized() const { return bWorldInitialized; }
    /** 怪物死亡入口调用：把剩余怪源纸条之一掉在尸体位置；4 张掉完为止。 */
    bool NotifyEnemyDied(AActor* Enemy);
    /** 玩家拾取纸条：记录线索并提示；同一张只能拾取一次。 */
    bool CollectNote(ARuinsPasswordNote* NoteActor, ARuinsMapCharacter* Player);
    ARuinsCryptexChest* GetChest() const { return Chest.Get(); }
private:
    FString SecretCode;
    bool bCodeReady = false;
    int32 AttemptsUsed = 0;
    bool bLocked = false;
    bool bOpened = false;
    TArray<int32> KnownDigits;
    TArray<FRuinsPuzzleNote> Notes;
    TWeakObjectPtr<ARuinsCryptexChest> Chest;
    bool bWorldInitialized = false;
    bool bContainerWaitLogged = false;
    double ContainerWaitStart = -1.0;
    TSet<TWeakObjectPtr<AActor>> MonsterNoteHosts;
    ERuinsPuzzleCodeResult RegisterWrongAttempt();
    bool SpawnNoteActor(int32 NoteIndex, const FVector& Location, const FString& Host);
};
