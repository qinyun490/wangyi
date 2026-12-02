// 系统：游戏 / 职责：见头文件 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsSquadBuilder.h"
#include "AI/RuinsSquadDirector.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Support.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    // 两种守卫各一只：地表用 BP_MossGuard，地下用 BP_TombGuard。
    // 路径写死且一定会用到 → 引用期加载；蓝图不在时只是留空，不会崩。
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M01(TEXT("/Game/AI/BP_MossGuard"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M02(TEXT("/Game/AI/BP_TombGuard"));
    SurfaceGuard = M01.Class;
    UndergroundGuard = M02.Class;
    DefaultPawnClass = ARuinsMapCharacter::StaticClass();
    HUDClass = ARuinsMapHUD::StaticClass();

    // 分阶段刷怪的类型池：5 种怪物类型（03 §3.6.4 的基础/远程/支援/侦察/强力）。
    // 用池而不是单个 AIPawnClass，是为了让 5 种真的都能上场——单个 AIPawnClass 永远只出一种，
    // M3 的"5 种怪物类型各自机制正确"就没法体现。
    // 用 Add() 逐个加（不用初始化列表）：TArray<TSubclassOf<>> 的花括号初始化在不同编译器上推导不稳
    AIPawnClasses.Add(AMJEnemy_Basic::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Ranged::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Support::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Scout::StaticClass());
    AIPawnClasses.Add(AMJEnemy_Heavy::StaticClass());
}

bool ARuinsMapGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // A newly logged-in controller starts in Spectating before it has its first pawn.
    // Use the engine's readiness / spectator-only checks for this initial spawn;
    // the match-mode filter treats that temporary state as a post-death spectator.
    return Result == EExtractionResult::Waiting && AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    // 每 1 秒看一眼：地表/地下子关卡一加载出来，就按巡逻路点把守卫刷进去。
    // 守卫是"加载后生成"而不是"预先摆在关卡里"，所以重开/换图不会残留上一局的尸体。
    PatrolLevelCheck -= DeltaSeconds;
    if (PatrolLevelCheck <= 0.f)
    {
        PatrolLevelCheck = 1.f;
        // 诊断（2026-12-02 加）：只在"还没刷过任何一层"时每秒打一次，用来量清卡在哪一步——
        // 是流送层没到、还是可见性没置、还是名字没匹配上。刷过之后就不再刷屏。
        if (PopulatedPatrolLevels.Num() == 0)
        {
            int32 VisibleCount = 0;
            for (const ULevelStreaming* S : GetWorld()->GetStreamingLevels())
            {
                if (S && S->IsLevelVisible()) ++VisibleCount;
            }
            UE_LOG(LogTemp, Display, TEXT("[Squad] 流送层检查：请求=%d 可见=%d（尚未刷过任何层）"),
                GetWorld()->GetStreamingLevels().Num(), VisibleCount);
        }
        for (const ULevelStreaming* Stream : GetWorld()->GetStreamingLevels())
        {
            if (!Stream || !Stream->IsLevelVisible()) continue;
            ULevel* Level = Stream->GetLoadedLevel();
            if (!Level || PopulatedPatrolLevels.Contains(Level)) continue;
            const FString Name = Stream->GetWorldAssetPackageName();
            const bool bDungeon = Name.EndsWith(TEXT("L_Underground"));
            if (bDungeon || Name.EndsWith(TEXT("L_Surface")))
            {
                PopulatedPatrolLevels.Add(Level);
                // 2026-12-02：从"刷单体守卫"改成"交给编队调度器"——
                // 所有怪只用五种类型、寻路复用守卫那套路点；
                // 调度器负责维持地表/地下上限（死亡补刷）与横穿队伍到终点离场。
                // （原来的 ARuinsPatrolGuard::Populate + SurfaceGuard/UndergroundGuard 保留但不再使用，
                //   守卫类与 5 个 BP_* 资产按需求方口径留着，不删。）
                if (!SquadDirector)
                {
                    SquadDirector = GetWorld()->SpawnActor<ARuinsSquadDirector>();
                }
                if (SquadDirector)
                {
                    SquadDirector->RegisterLevel(Level, bDungeon);
                }
            }
        }
    }
    // develop：结算后按 R 立刻重开本局（原对局模式在结算瞬间禁用了 pawn 输入，重启只能由 GameMode 负责）
    if (Result != EExtractionResult::Waiting && !IsRunning())
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
            if (PC->WasInputKeyJustPressed(EKeys::R)) { RestartRun(); return; }

    // main：结算画面停留 3 秒后自动回营地枢纽（L_QuestHub）；上面那句已经吃掉了"结算后按 R"，这里只管计时
    if (Result == EExtractionResult::Waiting || IsRunning() || bReturningToCamp) return;
    if (Result == EExtractionResult::Extracted) ExtractionResultSeconds += DeltaSeconds;
    if (ExtractionResultSeconds >= 3.f)
    {
        bReturningToCamp = true;
        UGameplayStatics::OpenLevel(this,TEXT("/Game/Quests/L_QuestHub"));
    }

}
