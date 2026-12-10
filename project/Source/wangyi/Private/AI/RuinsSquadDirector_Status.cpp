// 系统：刷怪 / 职责：编队状态自述（Ruins.SquadStatus 控制台命令 + 每队完整诊断） / 信号：无 / 方法：DumpStatus / 依赖：ARuinsSquadDirector, AEnemyCharacter, AAIController
// 挂载场景：ARuinsSquadDirector（控制台命令）；从 RuinsSquadDirector.cpp 拆出（2026-12-08，加帧时间仪表后该文件达 401 行）

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Navigation/PathFollowingComponent.h"

void ARuinsSquadDirector::DumpStatus() const
{
    // 人工敲命令时顺带两件事：① 移速审计（谁太快一眼有数）② 每队的**完整诊断**
    // （同步寻路 + 点投影 + 导航数据名）。这两件都是"热路径上默认一次都不做"的重活，
    // 放在手动命令里正合适 —— 人也等着看结果，跑得起。
    LogWalkSpeedAudit(/*bForce*/ true);

    UE_LOG(LogTemp, Display, TEXT("[Squad] ==== 编队状态：地表 %d/%d、地下 %d/%d，共 %d 支队伍，已登记 %d 层 ===="),
        CountAlive(false), SurfaceCap, CountAlive(true), DungeonCap, Squads.Num(), Levels.Num());

    for (const FSquad& Squad : Squads)
    {
        AEnemyCharacter* Head = Squad.Members.Num() > 0 ? Squad.Members[0].Get() : nullptr;
        float DistToExitMeters = -1.f;
        // 空判（2026-12-10）：临时点位可能已被外部销毁（关卡卸载），不能直接解引用
        const ARuinsPatrolPoint* ExitPoint = Squad.Points.Num() > 0 ? Squad.Points.Last() : nullptr;
        if (IsValid(Head) && IsValid(ExitPoint))
        {
            // 队头到"终点"的直线距离（米），用来判断它是不是快走到出口了
            DistToExitMeters = FVector::Dist(Head->GetActorLocation(), ExitPoint->GetActorLocation()) / 100.f;
        }
        UE_LOG(LogTemp, Display, TEXT("[Squad]   %-28s 成员 %d | %s·%s | 在战 %d | 队头到出口 %.1f m"),
            *Squad.RouteName.ToString(), Squad.Members.Num(),
            Squad.bDungeon ? TEXT("地下") : TEXT("地表"),
            Squad.bTransit ? TEXT("横穿") : TEXT("闭环"),
            Squad.bInCombat ? 1 : 0,
            DistToExitMeters);

        // 完整诊断（同步寻路）：只有手动命令走这一条，默认看门狗不打
        AAIController* AI = IsValid(Head) ? Cast<AAIController>(Head->GetController()) : nullptr;
        if (IsValid(Head) && IsValid(AI))
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad]   %-28s 诊断：MoveStatus=%d%s"),
                *Squad.RouteName.ToString(), (int32)AI->GetMoveStatus(),
                *CollectHeavyDiag(Head, Head->GetActorLocation(), Head->GetPatrolTarget()));
        }
    }
}

#if !UE_BUILD_SHIPPING
// 自测入口：控制台敲 Ruins.SquadStatus 就能看到当前编队全貌（上限/存活/在战/队头到出口的距离）。
// 为什么要有：编队系统的关键行为（补刷、横穿离场、续走路线）都是时间相关的，光看画面很难确认"是不是在按规则跑"。
static FAutoConsoleCommandWithWorld GSquadStatusCommand(
    TEXT("Ruins.SquadStatus"),
    TEXT("打印巡逻编队状态：上限/存活/在战/横穿/已续段数，以及每支队伍的路线与队头到出口的距离"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (!World) return;
        int32 Found = 0;
        for (TActorIterator<ARuinsSquadDirector> It(World); It; ++It)
        {
            It->DumpStatus();
            ++Found;
        }
        if (Found == 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Squad] 没找到编队调度器：先在遗迹地图里跑起来（L_Ruins_v009）再敲这条命令"));
        }
    }));
#endif
