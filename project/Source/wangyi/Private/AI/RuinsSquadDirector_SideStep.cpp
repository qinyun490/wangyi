// 系统：刷怪 / 职责：编队队头的侧向绕行（MoveStatus=Moving 但速度≈0 → 左右各试一次 200cm，绕 2 秒回路径），治"楼梯/墙角顶住不动" / 信号：无 / 方法：TrySideStep / 依赖：ARuinsSquadDirector, AEnemyCharacter, AAIController, UNavigationSystemV1
// 挂载场景：ARuinsSquadDirector::TickHeadWatchdog 定时调用（RuinsSquadDirector_Watchdog.cpp）；从该文件拆出（2026-12-10，守住单文件 ≤400 行）
//
// 为什么是"侧向"而不是"跳"（需求方 2026-12-10 明确否掉了 Jump）：这张图的台阶是 40cm 踏步 + 狭窄平台，
// 跳起来只会卡在天花板/栏杆上；横向挪一个身位，胶囊就能从台阶边沿脱离，寻路随即重新接上。
// 开关：Ruins.SquadSideStep（0=关，便于对照"顶住不动"的原始表现）。

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Engine/World.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Systems/RuinsPerfStats.h"

namespace
{
    // 侧向挪多远：200cm（一个身位，足够把胶囊从台阶边沿/墙角挪开）
    constexpr float SideStepDistanceCm = 200.f;
    // 绕多久再回路径：2 秒（需求方口径）
    constexpr float SideStepDurationSeconds = 2.f;
}

bool ARuinsSquadDirector::TrySideStep(FSquad& Squad, AEnemyCharacter* Head, AAIController* AI, float NowSeconds)
{
    UWorld* World = GetWorld();
    if (!World || !IsValid(Head) || !IsValid(AI))
    {
        return false;
    }

    const FVector Origin = Head->GetActorLocation();

    // 用"朝目标的方向"当基准而不是角色前向：角色前向正是当前可疑的那个量（朝向 bug），
    // 拿它算左右可能两个方向都指向墙里。
    FVector Forward = Head->GetVelocity().GetSafeNormal2D();
    if (Forward.IsNearlyZero())
    {
        if (const ARuinsPatrolPoint* Next = Head->GetPatrolTarget())
        {
            Forward = (Next->GetActorLocation() - Origin).GetSafeNormal2D();
        }
    }
    if (Forward.IsNearlyZero())
    {
        Forward = Head->GetActorForwardVector().GetSafeNormal2D();
    }
    if (Forward.IsNearlyZero())
    {
        return false;
    }
    const FVector Right(-Forward.Y, Forward.X, 0.f);

    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

    for (int32 Sign = -1; Sign <= 1; Sign += 2)
    {
        FVector TryTarget = Origin + Right * (Sign * SideStepDistanceCm);

        // 能投影就投影：目标落在导航外沿时，不投影的 MoveTo 会当场 Failed
        if (NavSys)
        {
            FNavLocation Projected;
            if (NavSys->ProjectPointToNavigation(TryTarget, Projected, FVector(150.f, 150.f, 200.f)))
            {
                TryTarget = Projected.Location;
            }
        }

        ++GRuinsPerf.PathRequests;
        EPathFollowingRequestResult::Type Result = AI->MoveToLocation(TryTarget, 40.f,
            /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
            /*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false,
            /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
        if (Result == EPathFollowingRequestResult::Failed)
        {
            // 寻路失败 → 直线兜底（与 MoveToNavPoint 同口径）：这张图导航不连通，横向 2 米走得了就行
            ++GRuinsPerf.PathFindFailures;
            Result = AI->MoveToLocation(TryTarget, 40.f,
                /*bStopOnOverlap*/ true, /*bUsePathfinding*/ false,
                /*bProjectDestinationToNavigation*/ false, /*bCanStrafe*/ false,
                /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
        }

        if (Result == EPathFollowingRequestResult::Failed)
        {
            continue;
        }

        ++Squad.SideStepCount;
        Squad.SideStepEndTime = NowSeconds + SideStepDurationSeconds;
        // 记下起点：2 秒后用"实际位移"验收这次绕行到底有没有用（MoveTo 的返回值不可信，
        // 直线兜底永远返回"已下发"，墙那边一动不动）。
        Squad.SideStepOrigin = Origin;
        Squad.bHeadAnchorValid = false;
        Squad.HeadNoProgressSeconds = 0.f;

        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 顶住 → 侧向绕行（MoveStatus=Moving 但速度 %.0f，已顶 %.1fs）→ 往%s 200cm（第 %d 次）"),
            *Squad.RouteName.ToString(), Head->GetVelocity().Size2D(), Squad.StallWhileMovingSeconds,
            Sign > 0 ? TEXT("右") : TEXT("左"), Squad.SideStepCount);
        PushSquadEvent(FString::Printf(TEXT("侧向绕行 %s #%d"), *Squad.RouteName.ToString(), Squad.SideStepCount));

        Squad.StallWhileMovingSeconds = 0.f;
        return true;
    }

    return false;
}
