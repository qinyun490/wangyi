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

        // 第一次观察，或者已经挪出阈值：把锚点挪到当前位置，重新计时
        if (!Squad.bHeadAnchorValid || FVector::Dist2D(Now, Squad.HeadAnchor) >= HeadStuckMinMove)
        {
            Squad.HeadAnchor = Now;
            Squad.bHeadAnchorValid = true;
            Squad.HeadNoProgressSeconds = 0.f;
            continue;
        }

        Squad.HeadNoProgressSeconds += DeltaSeconds;

        const bool bPathMoving = AI->GetMoveStatus() == EPathFollowingStatus::Moving;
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
