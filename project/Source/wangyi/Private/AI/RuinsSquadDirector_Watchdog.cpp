// 系统：刷怪 / 职责：编队队头卡住看门狗（位移锚点判定、换路点/重下移动指令，重诊断按 Ruins.SquadDiag 开关） / 信号：无 / 方法：TickHeadWatchdog, CollectHeavyDiag, DescribeSpawnSources / 依赖：ARuinsSquadDirector, AEnemyCharacter, UNavigationSystemV1
// 挂载场景：由 ARuinsSquadDirector::Tick **定时**调用（HeadWatchdogInterval，默认 0.5s，不再每帧）；从 RuinsSquadDirector.cpp 拆出（2026-12-02，原文件超 400 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "Characters/MJEnemyBase.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadDiag.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Game/SurvivalGameMode.h"
#include "Systems/MJPatrolSquadSpawner.h"
#include "Systems/MJTideSystem.h"
#include "Gameplay/MJPatrolRoute.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "Systems/RuinsPerfStats.h"

// ==== 侧向绕行（2026-12-10 治"楼梯/墙角顶住不动"）====
// 顶墙的特征**不是** MoveStatus=Idle（那是"没人推进"，第一条分支治的就是它），而是
// **MoveStatus=Moving 但速度≈0**：寻路认为自己在走，实际上被几何卡住了。
// 这种情况下换下一个路点治不了 —— 新路点还在同一个方向，队伍照样顶着墙；
// 唯一有效的动作是**横向挪一下**把胶囊从台阶/墙角里挪出来，然后再回路径。
// 默认开（1）；关掉（0）便于对照"绕行到底有没有用"。
int32 GRuinsSquadSideStep = 1;
static FAutoConsoleVariableRef GRuinsSquadSideStepRef(
    TEXT("Ruins.SquadSideStep"),
    GRuinsSquadSideStep,
    TEXT("编队队头侧向绕行（1=开，默认；0=关，对照用）：MoveStatus=Moving 但速度≈0 持续 1.5 秒时，左右各试一次 200cm 的 MoveTo"),
    ECVF_Default);

namespace
{
    // 速度低于它就算"顶住了"（厘米/秒）：正常步行是 300~500，20 基本等于原地
    constexpr float StallSpeedCmPerSec = 20.f;
    // 顶住多久才动手：1.5 秒（需求方 2026-12-10 口径），再短会误伤"刚从静止起步"
    constexpr float SideStepStallSeconds = 1.5f;
    // 侧向挪多远：200cm（一个身位，足够把胶囊从台阶边沿/墙角挪开）
    constexpr float SideStepDistanceCm = 200.f;
    // 绕多久再回路径：2 秒（需求方口径）
    constexpr float SideStepDurationSeconds = 2.f;
}


int32 ARuinsSquadDirector::TickHeadWatchdog(float DeltaSeconds)
{
    // 调用方（Tick）已经保证这里不是每帧跑（HeadWatchdogInterval 定时触发），
    // 传进来的 DeltaSeconds 是**实际经过的时间**（掉帧时窗口计时才不会失真）。
    UWorld* World = GetWorld();
    const float NowSeconds = World ? World->GetTimeSeconds() : 0.f;
    int32 Evaluated = 0;

    for (FSquad& Squad : Squads)
    {
        // 战斗中的队伍"站着打"是正常的；队伍没路线时也没有"下一个路点"可换
        if (Squad.bInCombat || Squad.Members.Num() == 0 || Squad.Points.Num() < 2)
        {
            Squad.bHeadAnchorValid = false;
            Squad.HeadNoProgressSeconds = 0.f;
            continue;
        }

        AEnemyCharacter* Head = Squad.Members[0].Get();
        AAIController* AI = (Head && Head->Health > 0.f) ? Cast<AAIController>(Head->GetController()) : nullptr;
        if (!IsValid(Head) || !IsValid(AI) || Head->IsDying())
        {
            Squad.bHeadAnchorValid = false;
            Squad.HeadNoProgressSeconds = 0.f;
            continue;
        }

        // 边缘过境队被 AI 移动 LOD 冻结时，由 TickFrozenAdvance 按步行速度沿路径推进（不扫掠/不寻路）。
        // 那不是"卡住"：这里直接跳过，否则会不断换路点/重下 MoveTo，把冻结推进的段索引打乱。
        if (Squad.bEdgeTransit)
        {
            const AMJEnemyBase* HeadBase = Cast<AMJEnemyBase>(Head);
            if (HeadBase && HeadBase->IsLODFrozen())
            {
                Squad.bHeadAnchorValid = false;
                Squad.HeadNoProgressSeconds = 0.f;
                continue;
            }
        }

        ++Evaluated;

        // 2026-12-07 治"卡顿"：同一支队伍两次"换路点 / 重下移动指令"之间至少隔 RepathMinInterval，
        // 否则反复 MoveTo 会把寻路请求一次次打回起点（刚下发就被下一次触发顶掉，队伍反而走不动）。
        const bool bRepathAllowed = (NowSeconds - Squad.LastRepathTime) >= RepathMinInterval;

        const FVector Now = Head->GetActorLocation();
        const bool bPathMoving = AI->GetMoveStatus() == EPathFollowingStatus::Moving;
        const float Speed2D = Head->GetVelocity().Size2D();

        // ---- 侧向绕行状态机（2026-12-10）----
        // 正在绕：什么都不做，等它走完 2 秒（这期间"卡住"判定必须让路，否则会把绕行打断）。
        if (Squad.SideStepEndTime > 0.f)
        {
            if (NowSeconds < Squad.SideStepEndTime)
            {
                continue;
            }

            // 绕行结束：先用**实际位移**验收它到底有没有把胶囊挪出来（2026-12-10）。
            // 只信 MoveTo 的返回值是不够的 —— 直线兜底永远返回"已下发"，墙那边一动不动。
            const float SideMoved = FVector::Dist2D(Head->GetActorLocation(), Squad.SideStepOrigin);
            Squad.SideStepEndTime = 0.f;
            Squad.bHeadAnchorValid = false;
            Squad.HeadNoProgressSeconds = 0.f;
            Squad.StallWhileMovingSeconds = 0.f;

            if (SideMoved >= HeadStuckMinMove)
            {
                // 挪出来了 → 回当前路点继续走（目的地不变）
                Squad.SideStepFailStreak = 0;
                Squad.SideStepCooldownUntil = NowSeconds + 1.f;
                if (const ARuinsPatrolPoint* Back = Head->GetPatrolTarget())
                {
                    ++GRuinsPerf.PathRequests;
                    EPathFollowingRequestResult::Type BackResult = AI->MoveToLocation(Back->GetActorLocation(), 60.f,
                        /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
                        /*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false,
                        /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                    if (BackResult == EPathFollowingRequestResult::Failed)
                    {
                        ++GRuinsPerf.PathFindFailures;
                        AI->MoveToLocation(Back->GetActorLocation(), 60.f, true, false, false, false, nullptr, true);
                    }
                    UE_LOG(LogTemp, Display, TEXT("[Squad] %s 侧向绕行结束（位移 %.0fcm）→ 回到路点 %d（累计绕行 %d 次）"),
                        *Squad.RouteName.ToString(), SideMoved, Head->GetPatrolTargetIndex(), Squad.SideStepCount);
                }
            }
            else
            {
                // 两侧都是墙：再绕也是原地横跳。退避 20 秒，把处理权交回下面的
                // "换路点 / 重下指令"分支（它会跳过到不了的路点），别在这里空转刷日志。
                ++Squad.SideStepFailStreak;
                Squad.SideStepCooldownUntil = (Squad.SideStepFailStreak >= 2) ? (NowSeconds + 20.f) : (NowSeconds + 1.f);
                UE_LOG(LogTemp, Display, TEXT("[Squad] %s 侧向绕行无效（绕了 %.0fcm，连续 %d 次）→ %s"),
                    *Squad.RouteName.ToString(), SideMoved, Squad.SideStepFailStreak,
                    Squad.SideStepFailStreak >= 2 ? TEXT("交给看门狗换路点") : TEXT("换另一侧再试"));
            }
            continue;
        }

        // "想走但走不动"累计：MoveStatus 还是 Moving、速度却 ≈0。
        // 用累计时长而不是瞬时速度：起步/急停都会短暂掉到 0，只有持续顶住才算卡。
        if (bPathMoving && Speed2D < StallSpeedCmPerSec)
        {
            Squad.StallWhileMovingSeconds += DeltaSeconds;
        }
        else
        {
            Squad.StallWhileMovingSeconds = 0.f;
        }

        if (GRuinsSquadSideStep > 0
            && Squad.StallWhileMovingSeconds >= SideStepStallSeconds
            && NowSeconds >= Squad.SideStepCooldownUntil)
        {
            if (TrySideStep(Squad, Head, AI, NowSeconds))
            {
                continue;
            }
            // 左右都下不动指令：退避 1 秒再试，别每 0.5 秒打一次寻路请求（那本身就会造成卡顿）
            Squad.SideStepCooldownUntil = NowSeconds + 1.f;
            Squad.StallWhileMovingSeconds = 0.f;
        }

        // 第一次观察，或者已经挪出阈值：把锚点挪到当前位置，重新计时
        if (!Squad.bHeadAnchorValid || FVector::Dist2D(Now, Squad.HeadAnchor) >= HeadStuckMinMove)
        {
            Squad.HeadAnchor = Now;
            Squad.bHeadAnchorValid = true;
            Squad.HeadNoProgressSeconds = 0.f;
            continue;
        }

        Squad.HeadNoProgressSeconds += DeltaSeconds;

        bool bTripped = false;

        if (!bPathMoving && Squad.HeadNoProgressSeconds >= HeadStuckWindow)
        {
            if (!bRepathAllowed)
            {
                // 刚重下过、间隔还没到：等下一次看门狗再说。
                // 这里**不**重开观察窗口（让"没进度"继续累计），也**不**打日志 ——
                // 限频的意义就是"没做事就别刷屏"。
                continue;
            }

            // ① 路径跟随早就不推了（到了点没人推进 / 寻路失败后没人重下）→ 换下一个路点。
            //    换完必须**自己再下一次移动指令**：行为树节点的"已下发目标"记忆还停在旧点，
            //    它只在"离旧目标够近"时才重下，否则会把新路点一直挂在墙上——这正是"原地不动"的成因之一。
            const float Moved = FVector::Dist2D(Now, Squad.HeadAnchor);
            Head->AdvancePatrolTarget();
            // 换了目标点 = 绕行/重下的失败计数重新开始（它们都是"针对上一个点"的账）
            Squad.PushRetryStreak = 0;
            Squad.SideStepFailStreak = 0;
            Squad.SideStepCooldownUntil = 0.f;
            const ARuinsPatrolPoint* Next = Head->GetPatrolTarget();
            int32 MoveResult = -1;
            if (Next)
            {
                // bProjectDestinationToNavigation=true 是**必须**的（2026-12-02 修"原地不动"）：
                // AAIController::MoveToLocation 这个参数默认 false，路点只要稍微离开导航网格就当场 Failed。
                ++GRuinsPerf.PathRequests;
                MoveResult = (int32)AI->MoveToLocation(Next->GetActorLocation(), 60.f,
                    /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
                    /*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false,
                    /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                if (MoveResult == (int32)EPathFollowingRequestResult::Failed)
                {
                    // 寻路失败 → 退化成直线（与 UBTTaskNode_Patrol::MoveToNavPoint 同一口径）：
                    // 这张图实测"找不到连通路径"，但"站着不动"不该是结果。
                    ++GRuinsPerf.PathFindFailures;
                    MoveResult = (int32)AI->MoveToLocation(Next->GetActorLocation(), 60.f,
                        /*bStopOnOverlap*/ true, /*bUsePathfinding*/ false,
                        /*bProjectDestinationToNavigation*/ false, /*bCanStrafe*/ false,
                        /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                }
            }
            // 默认只打一行短日志（路线名 / 位移 / 秒数 / 目标距离 / MoveStatus / MoveTo）。
            // 完整诊断字段（同步寻路 + 点投影 + 导航数据名）**只在 Ruins.SquadDiag 打开时**才补在末尾：
            // 那些查询正是"卡顿"的元凶 —— 导航网格不连通时几乎每队都会走这条分支。
            const FString DiagSuffix = (GRuinsSquadDiag > 0) ? CollectHeavyDiag(Head, Now, Next) : FString();
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 队头卡住 → 换下一个路点（%d），窗口内位移 %.0fcm / %.1fs（到目标 %.1fm、速度 %.0f、MoveStatus=%d、路点=%d、MoveTo=%d%s）"),
                *Squad.RouteName.ToString(), Head->GetPatrolTargetIndex(), Moved, Squad.HeadNoProgressSeconds,
                Next ? FVector::Dist2D(Now, Next->GetActorLocation()) / 100.f : -1.f,
                Head->GetVelocity().Size2D(), (int32)AI->GetMoveStatus(), Head->PatrolPoints.Num(),
                MoveResult, *DiagSuffix);
            PushSquadEvent(FString::Printf(TEXT("换路点 %s #%d"), *Squad.RouteName.ToString(), Head->GetPatrolTargetIndex()));
            Squad.LastRepathTime = NowSeconds;
            bTripped = true;
        }
        else if (bPathMoving && Squad.HeadNoProgressSeconds >= HeadPushRetryWindow)
        {
            if (!bRepathAllowed)
            {
                continue;
            }

            // ② MoveStatus 还是 Moving、但被同伴顶住原地打转 → 对同一个点重下移动指令把它顶出去。
            //    窗口更长：给"正在挤过去"留余地；而且不换路点，避免队伍被挤一下就跳点。
            const ARuinsPatrolPoint* Target = Head->GetPatrolTarget();
            if (Target)
            {
                ++GRuinsPerf.PathRequests;
                AI->MoveToLocation(Target->GetActorLocation(), 60.f);
                const FString DiagSuffix = (GRuinsSquadDiag > 0) ? CollectHeavyDiag(Head, Now, Target) : FString();
                UE_LOG(LogTemp, Display, TEXT("[Squad] %s 队头被推挤未前进（位移 %.0fcm / %.1fs）→ 重下移动指令%s"),
                    *Squad.RouteName.ToString(), FVector::Dist2D(Now, Squad.HeadAnchor), Squad.HeadNoProgressSeconds,
                    *DiagSuffix);
                Squad.LastRepathTime = NowSeconds;
                bTripped = true;

                // ②.1 跳点兜底（2026-12-10）：同一个点连"重下指令"两次都挪不动，说明它根本到不了
                //     （墙后 / 楼里 / 台阶另一侧）。这时继续对着墙顶就是无限卡住 —— 跳过这个路点，
                //     让队伍沿路径继续往终点推进（终点离得够近就会被 TickExitDespawn 收走）。
                //     只在"还没到最后一点"时跳：最后一点本身就是出口，跳过去反而会绕回头路。
                if (++Squad.PushRetryStreak >= 2 && Head->GetPatrolTargetIndex() < Head->PatrolPoints.Num() - 1)
                {
                    Squad.PushRetryStreak = 0;
                    Head->AdvancePatrolTarget();
                    if (const ARuinsPatrolPoint* SkipTo = Head->GetPatrolTarget())
                    {
                        ++GRuinsPerf.PathRequests;
                        AI->MoveToLocation(SkipTo->GetActorLocation(), 60.f,
                            /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
                            /*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false,
                            /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 连续 2 次重下仍无位移 → 跳过到路点 %d（这张图的墙后点走不过去）"),
                            *Squad.RouteName.ToString(), Head->GetPatrolTargetIndex());
                        PushSquadEvent(FString::Printf(TEXT("跳点 %s #%d"), *Squad.RouteName.ToString(), Head->GetPatrolTargetIndex()));
                    }
                }
            }
        }

        // 触发过一次就重开一轮观察（没触发就保持锚点继续累计）
        if (bTripped)
        {
            Squad.HeadAnchor = Now;
            Squad.HeadNoProgressSeconds = 0.f;
        }
    }

    return Evaluated;
}

// ==== 重诊断（2026-12-07 移出热路径）====
// 同步全路径查询 + 点投影 + 导航数据查询：**只有** Ruins.SquadDiag > 0 或人工敲
// Ruins.SquadStatus 时才跑。默认一次都不跑 —— 这正是"周期性顿卡"的直接来源。
// 返回带括号的诊断串，方便直接补在任何一行日志末尾。
FString ARuinsSquadDirector::CollectHeavyDiag(AEnemyCharacter* Head, const FVector& Now, const ARuinsPatrolPoint* Next) const
{
    UWorld* World = GetWorld();
    UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;

    // 人是不是站在导航网格上（MoveTo 失败时用来分清"没有导航数据"还是"AI 层的问题"）
    FNavLocation ProjectedLocation;
    const bool bOnNavMesh = NavSys
        && NavSys->ProjectPointToNavigation(Now, ProjectedLocation, FVector(200.f, 200.f, 400.f));

    // NavData   = 默认导航数据实例（NONE 说明这张图根本没有能被默认 agent 用的 RecastNavMesh）
    // PathFound = 用同步寻路直接问一次"这两点之间有没有路"
    FString NavDataName = TEXT("<无导航系统>");
    FString PawnNavDataName = TEXT("-");
    FString PathInfo = TEXT("-");
    if (NavSys)
    {
        const ANavigationData* DefaultNav = NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
        NavDataName = DefaultNav ? DefaultNav->GetName() : TEXT("<NONE>");

        const ANavigationData* PawnNav = (Head && Head->GetCharacterMovement())
            ? NavSys->GetNavDataForProps(Head->GetCharacterMovement()->NavAgentProps)
            : nullptr;
        PawnNavDataName = PawnNav ? PawnNav->GetName() : TEXT("<NONE>");

        if (Next)
        {
            UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
                World, Now, Next->GetActorLocation(), Head);
            PathInfo = !Path ? TEXT("空")
                : Path->IsPartial() ? FString::Printf(TEXT("部分/%d点"), Path->PathPoints.Num())
                : FString::Printf(TEXT("完整/%d点"), Path->PathPoints.Num());
        }
    }

    return FString::Printf(TEXT("（诊断：导航系统=%s、在导航上=%s、默认导航=%s、本Pawn导航=%s、路径=%s）"),
        NavSys ? TEXT("有") : TEXT("无"), bOnNavMesh ? TEXT("是") : TEXT("否"),
        *NavDataName, *PawnNavDataName, *PathInfo);
}

FString ARuinsSquadDirector::DescribeSpawnSources() const
{
    UWorld* World = GetWorld();
    const ASurvivalGameMode* Mode = World ? World->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    const bool bWave = Mode && Mode->bEnableWaveSpawning;

    // 样条过境队：数"场上真的有几个刷队器"，而不是只看开关——
    // 地图里手放的刷队器不受 bEnsurePatrolSquadSpawner 影响，必须让人看得见。
    int32 SplineSpawners = 0;
    int32 SplineRoutes = 0;
    int32 TideSystems = 0;
    if (World)
    {
        for (TActorIterator<AMJPatrolSquadSpawner> It(World); It; ++It) ++SplineSpawners;
        for (TActorIterator<AMJPatrolRoute> It(World); It; ++It) ++SplineRoutes;

        // 潮汐系统（AMJTideSystem，2026-12-07 顺手确认）：
        // 它自己 SpawnWave 刷怪、还会按阶段乘怪移速，但**全工程没有任何地方 SpawnActor 它**，
        // 所以只可能被"摆进关卡"。运行时数一下：有就说明它也在刷怪/加速（与编队调度器叠加）。
        for (TActorIterator<AMJTideSystem> It(World); It; ++It) ++TideSystems;
    }

    if (TideSystems > 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Squad] 场上有 %d 个潮汐系统（AMJTideSystem）：它也在刷怪并按阶段乘怪移速，与编队调度器叠加"), TideSystems);
    }

    FString Extra;
    if (SplineSpawners > 0 || TideSystems > 0)
    {
        Extra = (SplineSpawners > 0)
            ? FString::Printf(TEXT("，场上还有 %d 个过境队刷怪器（样条 %d 条）"), SplineSpawners, SplineRoutes)
            : FString();
        if (TideSystems > 0)
        {
            Extra += FString::Printf(TEXT("，场上还有 %d 个潮汐系统"), TideSystems);
        }
    }
    return FString::Printf(TEXT("编队调度器（波次=%s，过境队=%s%s）"),
        bWave ? TEXT("开") : TEXT("关"),
        SplineSpawners > 0 ? TEXT("开") : TEXT("关"),
        *Extra);
}
