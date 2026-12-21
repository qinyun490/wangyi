// 系统：刷怪 / 职责：边缘队"临时点位"的账本与周期对账——生成登记、销毁记账、10 秒清账（全灭队伍 + 游离点位回收）、30 秒存活统计，治"越玩越卡" / 信号：无 / 方法：RegisterTempPoint, DestroyTempPoint, AuditTempPoints / 依赖：ARuinsSquadDirector, ARuinsPatrolPoint, AEnemyCharacter, ULevel
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（内部两个定时窗口）；生成/销毁分别在 RuinsSquadDirector_Edge.cpp / _Frozen.cpp
//
// 为什么要有（2026-12-10，L0："修复当游戏开始一段时间后随着巡逻队的刷新变得卡顿的问题"）：
//   每支边缘队都会 SpawnActor 5~7 个 ARuinsPatrolPoint 当临时路点。这些点是**运行时 Actor**，
//   不属于关卡，必须由调度器自己销毁。只要有任意一条生命周期路径（离场 / 全灭 / 关卡卸载 /
//   模式切换 / EndPlay）漏了 ReleaseSquadPoints，点位就会一直累积；Actor 越多，nav octree
//   与世界 tick 越慢 —— 表现正是"开局顺，越玩越卡"。
//   光靠"每条路径都记得清理"是审计不出来的（人会漏、以后加路径也会漏），所以这里再补一道
//   账本：登记 → 记账 → 周期对账，守恒被破坏时**立刻在日志里喊出来**，并且顺手回收游离点位。
//
// 为什么账本持**强引用**（2026-12-10 实测教训）：
//   一开始用 TWeakObjectPtr 登记，结果 180 秒跑里 78 个点位有 29 个"凭空消失"。
//   原因不是泄漏而是**反向**问题：FSquad::Points 是裸指针不是 UPROPERTY，点位的唯一强引用
//   在怪物自己的 PatrolPoints（UPROPERTY）上；怪一死，点位就没人引用，下一次 GC 直接收走。
//   于是队伍手里留下一堆悬空裸指针（对已释放内存调 IsValid 是未定义行为）。
//   改成 TObjectPtr 之后：点位的生命周期只由本账本决定，销毁必须走 DestroyTempPoint，
//   账目守恒也就是真的守恒了。

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"   // TActorIterator（只在 30 秒统计里走）
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
    // 对账 / 存活统计的窗口（秒）。需求方口径：点位 10 秒一次、存活 30 秒一次。
    constexpr float TempAuditInterval = 10.f;
    constexpr float SurvivalLogInterval = 30.f;
}

void ARuinsSquadDirector::RegisterTempPoint(ARuinsPatrolPoint* Point)
{
    if (!IsValid(Point))
    {
        return;
    }
    FTempPointRecord Record;
    Record.Point = Point;
    Record.bCounted = false;
    TempPointRegistry.Add(Record);
    ++TempPointsSpawned;
}

void ARuinsSquadDirector::DestroyTempPoint(ARuinsPatrolPoint* Point)
{
    if (!Point)
    {
        return;
    }

    // 先在账本里认领这一笔（避免对账把它当成"外部销毁"再记一次）
    for (FTempPointRecord& Record : TempPointRegistry)
    {
        if (Record.Point == Point)
        {
            Record.bCounted = true;
            break;
        }
    }

    // 已经被别处销毁（关卡卸载 / 外部 Destroy）的：什么都不做 ——
    // 销毁计数由 10 秒清账在"剪掉失效条目"时补记，账目仍然守恒。
    if (!IsValid(Point))
    {
        return;
    }
    Point->Destroy();
    ++TempPointsDestroyed;
}

void ARuinsSquadDirector::AuditTempPoints(float DeltaSeconds)
{
    UWorld* World = GetWorld();
    if (!World)
    {
        return;
    }

    // ---------------------------------------------------------------
    // ① 10 秒清账
    // ---------------------------------------------------------------
    TempAuditTimer -= DeltaSeconds;
    if (TempAuditTimer <= 0.f)
    {
        TempAuditTimer = TempAuditInterval;

        // 1) 全员失效（或成员已清空）的队伍：先清临时点位，再从 Squads 里移除。
        //    常规路径（每帧的 RemoveEmptySquads / 离场 TickExitDespawn）已经处理过绝大多数情况，
        //    这一条是**兜底**：任何一条路径漏了，最迟 10 秒后也会被清掉。
        int32 PurgedSquads = 0;
        for (int32 i = Squads.Num() - 1; i >= 0; --i)
        {
            FSquad& Squad = Squads[i];
            bool bAllGone = true;
            for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
            {
                if (Member.IsValid())
                {
                    bAllGone = false;
                    break;
                }
            }
            if (bAllGone)
            {
                ReleaseSquadPoints(Squad);   // 内部只销毁 bEdgeTransit 的临时点位
                Squads.RemoveAt(i);
                ++PurgedSquads;
            }
        }

        // 2) 剪掉失效条目：被外部销毁（关卡卸载）的在这里补记"销毁"，账目才不会假性不平
        int32 PrunedExternal = 0;
        for (int32 i = TempPointRegistry.Num() - 1; i >= 0; --i)
        {
            if (IsValid(TempPointRegistry[i].Point))
            {
                continue;
            }
            if (!TempPointRegistry[i].bCounted)
            {
                ++TempPointsDestroyed;
                ++TempPointsExternal;
                ++PrunedExternal;
            }
            TempPointRegistry.RemoveAt(i);
        }

        // 3) 游离点位回收：还活着、但没有任何在编队伍引用它 —— 说明生成它的那条路径漏了清理。
        //    直接销毁，保证"临时点位"数量**有界**（上限 = 队伍数 × 路径点数），不会单调增长。
        TSet<const ARuinsPatrolPoint*> Referenced;
        for (const FSquad& Squad : Squads)
        {
            for (const ARuinsPatrolPoint* Point : Squad.Points)
            {
                if (IsValid(Point))
                {
                    Referenced.Add(Point);
                }
            }
        }
        int32 Orphans = 0;
        for (int32 i = TempPointRegistry.Num() - 1; i >= 0; --i)
        {
            ARuinsPatrolPoint* Point = TempPointRegistry[i].Point;
            if (!IsValid(Point) || Referenced.Contains(Point))
            {
                continue;
            }
            Point->Destroy();
            TempPointRegistry.RemoveAt(i);
            ++TempPointsDestroyed;
            ++Orphans;
        }

        // 4) 守恒日志：累计生成 == 累计销毁 + 当前。
        //    "本层"= 地表层（主层）当前持有的临时点位；地下层数量 = 当前 - 本层。
        const int32 Live = TempPointRegistry.Num();
        int32 LiveSurface = 0;
        for (const FTempPointRecord& Record : TempPointRegistry)
        {
            const ARuinsPatrolPoint* Point = Record.Point;
            if (!Point)
            {
                continue;
            }
            for (const FLevelRoutes& Layer : Levels)
            {
                if (!Layer.bDungeon && Layer.Level.Get() == Point->GetLevel())
                {
                    ++LiveSurface;
                    break;
                }
            }
        }
        if (Levels.Num() == 0)
        {
            LiveSurface = Live;
        }

        if (PurgedSquads > 0 || Orphans > 0 || PrunedExternal > 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Squad] 临时点位清账：清理空队 %d 支 / 回收游离点位 %d 个 / 外部已销毁 %d 个"),
                PurgedSquads, Orphans, PrunedExternal);
        }

        UE_LOG(LogTemp, Display, TEXT("[Squad] 临时点位：当前 %d 个（本层 %d / 累计生成 %d / 累计销毁 %d）"),
            Live, LiveSurface, TempPointsSpawned, TempPointsDestroyed);

        if (TempPointsSpawned != TempPointsDestroyed + Live && !bLedgerWarned)
        {
            bLedgerWarned = true;
            UE_LOG(LogTemp, Error, TEXT("[Squad] 临时点位账目不平：累计生成 %d ≠ 累计销毁 %d + 当前 %d（差 %d）——有销毁路径绕过了 DestroyTempPoint"),
                TempPointsSpawned, TempPointsDestroyed, Live, TempPointsSpawned - TempPointsDestroyed - Live);
        }
    }

    // ---------------------------------------------------------------
    // ② 30 秒存活统计（泄漏自证：这三个数只要单调上涨就是漏了）
    // ---------------------------------------------------------------
    SurvivalLogTimer -= DeltaSeconds;
    if (SurvivalLogTimer <= 0.f)
    {
        SurvivalLogTimer = SurvivalLogInterval;

        int32 EnemyActors = 0;
        int32 TotalActors = 0;
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            ++TotalActors;
            if (It->IsA<AEnemyCharacter>())
            {
                ++EnemyActors;
            }
        }

        // 动态加载自证（L0 2026-12-16）：场上队伍成员离玩家的最远距离应始终 <= Ruins.UnloadRadius
        float FarthestCm = -1.f;
        if (const APlayerController* PC = World->GetFirstPlayerController())
        {
            if (const APawn* Player = PC->GetPawn())
            {
                FarthestCm = 0.f;
                const FVector PlayerLocation = Player->GetActorLocation();
                for (const FSquad& Squad : Squads)
                {
                    for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
                    {
                        const AEnemyCharacter* Enemy = Member.Get();
                        if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed()) continue;
                        FarthestCm = FMath::Max(FarthestCm, FVector::Dist2D(Enemy->GetActorLocation(), PlayerLocation));
                    }
                }
            }
        }

        UE_LOG(LogTemp, Display, TEXT("[Squad] 存活统计：队伍 %d / 怪 %d / 临时点位 %d / Actor 总数 %d / 最远距离 %.0fm"),
            Squads.Num(), EnemyActors, TempPointRegistry.Num(), TotalActors, FarthestCm / 100.f);
    }
}
