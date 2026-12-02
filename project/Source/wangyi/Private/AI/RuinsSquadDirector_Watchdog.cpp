// 系统：刷怪 / 职责：编队队头卡住看门狗（位移锚点判定、换路点/重下移动指令，含诊断字段日志） / 信号：无 / 方法：TickHeadWatchdog / 依赖：ARuinsSquadDirector, AEnemyCharacter, UNavigationSystemV1
// 挂载场景：由 ARuinsSquadDirector::Tick 每帧调用；从 RuinsSquadDirector.cpp 拆出（2026-12-02，原文件超 400 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Game/SurvivalGameMode.h"
#include "Systems/MJPatrolSquadSpawner.h"
#include "Gameplay/MJPatrolRoute.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"


void ARuinsSquadDirector::TickHeadWatchdog(float DeltaSeconds)
{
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
                MoveResult = (int32)AI->MoveToLocation(Next->GetActorLocation(), 60.f,
                    /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
                    /*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ true,
                    /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                if (MoveResult == (int32)EPathFollowingRequestResult::Failed)
                {
                    // 寻路失败 → 退化成直线（与 UBTTaskNode_Patrol::MoveToNavPoint 同一口径）：
                    // 这张图实测"找不到连通路径"，但"站着不动"不该是结果。
                    MoveResult = (int32)AI->MoveToLocation(Next->GetActorLocation(), 60.f,
                        /*bStopOnOverlap*/ true, /*bUsePathfinding*/ false,
                        /*bProjectDestinationToNavigation*/ false, /*bCanStrafe*/ true,
                        /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
                }
            }
            // 导航诊断（2026-12-02）：MoveTo 明明下发了，3 秒后 MoveStatus 还是 Idle、速度为 0——
            // 要先分清是"下发失败"、"寻路失败"还是"根本没导航数据"。这三项足够定位。
            //   MoveResult: 0=Failed 1=AlreadyAtGoal 2=RequestSuccessful
            UWorld* World = GetWorld();
            UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
            FNavLocation ProjectedLocation;
            const bool bOnNavMesh = NavSys && Next
                && NavSys->ProjectPointToNavigation(Now, ProjectedLocation, FVector(200.f, 200.f, 400.f));
            // 关键诊断：MoveTo 返回 0(Failed) 到底是"没有默认导航数据 / 找不到路径"还是"AI 层的问题"。
            //   NavData   = 默认导航数据实例（NONE 说明这张图根本没有能被默认 agent 用的 RecastNavMesh）
            //   PathFound = 用同步寻路直接问一次"这两点之间有没有路"
            FString NavDataName = TEXT("<无导航系统>");
            FString PawnNavDataName = TEXT("-");
            FString PathInfo = TEXT("-");
            if (NavSys)
            {
                const ANavigationData* DefaultNav = NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
                NavDataName = DefaultNav ? DefaultNav->GetName() : TEXT("<NONE>");
                const ANavigationData* PawnNav = NavSys->GetNavDataForProps(Head->GetCharacterMovement()->NavAgentProps);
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
            // 诊断字段（2026-12-02）：真机上一眼分清是"到了点没推进"还是"根本没在走"——
            //   到目标距离≈0 + 速度≈0 → 巡逻进度问题（换路点就能救）；
            //   到目标距离很大 + 速度 0 + MoveStatus=Idle → MoveTo 压根没生效（导航/行为树问题，换路点救不了）。
            UE_LOG(LogTemp, Display, TEXT("[Squad] %s 队头卡住 → 换下一个路点（%d），窗口内位移 %.0fcm / %.1fs（到目标 %.1fm、速度 %.0f、MoveStatus=%d、路点=%d、MoveTo=%d、导航系统=%s、在导航上=%s、默认导航=%s、本Pawn导航=%s、路径=%s）"),
                *Squad.RouteName.ToString(), Head->GetPatrolTargetIndex(), Moved, Squad.HeadNoProgressSeconds,
                Next ? FVector::Dist2D(Now, Next->GetActorLocation()) / 100.f : -1.f,
                Head->GetVelocity().Size2D(), (int32)AI->GetMoveStatus(), Head->PatrolPoints.Num(),
                MoveResult, NavSys ? TEXT("有") : TEXT("无"), bOnNavMesh ? TEXT("是") : TEXT("否"),
                *NavDataName, *PawnNavDataName, *PathInfo);
            bTripped = true;
        }
        else if (bPathMoving && Squad.HeadNoProgressSeconds >= HeadPushRetryWindow)
        {
            // ② MoveStatus 还是 Moving、但被同伴顶住原地打转 → 对同一个点重下移动指令把它顶出去。
            //    窗口更长：给"正在挤过去"留余地；而且不换路点，避免队伍被挤一下就跳点。
            const ARuinsPatrolPoint* Target = Head->GetPatrolTarget();
            if (Target)
            {
                AI->MoveToLocation(Target->GetActorLocation(), 60.f);
                UE_LOG(LogTemp, Display, TEXT("[Squad] %s 队头被推挤未前进（位移 %.0fcm / %.1fs）→ 重下移动指令"),
                    *Squad.RouteName.ToString(), FVector::Dist2D(Now, Squad.HeadAnchor), Squad.HeadNoProgressSeconds);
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
    if (World)
    {
        for (TActorIterator<AMJPatrolSquadSpawner> It(World); It; ++It) ++SplineSpawners;
        for (TActorIterator<AMJPatrolRoute> It(World); It; ++It) ++SplineRoutes;
    }

    FString Extra;
    if (SplineSpawners > 0)
    {
        Extra = FString::Printf(TEXT("，场上还有 %d 个过境队刷怪器（样条 %d 条）"), SplineSpawners, SplineRoutes);
    }
    return FString::Printf(TEXT("编队调度器（波次=%s，过境队=%s%s）"),
        bWave ? TEXT("开") : TEXT("关"),
        SplineSpawners > 0 ? TEXT("开") : TEXT("关"),
        *Extra);
}

