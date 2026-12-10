// 系统：刷怪 / 职责：边缘过境实现——随机边缘生成一支、临时路点落地、被 LOD 冻结时沿路径廉价推进、到另一侧边缘离场并清理临时点位 / 信号：无 / 方法：TickEdgeTransit, TrySpawnEdgeSquad, CacheLevelBounds, TickFrozenAdvance, TickExitDespawn, ReleaseSquadPoints, RemoveEmptySquads, EndPlay / 依赖：ARuinsSquadDirector, FRuinsSquadTransit, FRuinsSquadBuilder, ARuinsPatrolPoint, AEnemyCharacter, AMJEnemyBase, UNavigationSystemV1
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（Ruins.SquadMode=1）；TickExitDespawn 从 RuinsSquadDirector.cpp 拆到这里（2026-12-10）

#include "AI/RuinsSquadDirector.h"

#include "AI/BTTaskNode_Patrol.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadBuilder.h"
#include "AI/RuinsSquadTransit.h"
#include "Characters/MJEnemyBase.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Systems/RuinsPerfStats.h"

namespace
{
    // 导航吸附范围：边缘取样点常落在导航网格外沿，XY 给足 10 米才能吸到里侧的可走面
    const FVector EdgeProjectExtent(1000.f, 1000.f, 1500.f);

    /** 把点吸附到导航；失败再做一次向下落体（地下层有天花板，不能从顶部往下打）。失败就保留原点 */
    bool ProjectEdgePoint(UNavigationSystemV1* NavSys, const ANavigationData* NavData, UWorld* World,
        const FBox& Bounds, FVector& Point)
    {
        if (NavSys && NavData)
        {
            FNavLocation Projected;
            if (NavSys->ProjectPointToNavigation(Point, Projected, EdgeProjectExtent, NavData))
            {
                Point = Projected.Location;
                return true;
            }
        }

        // 退化：从包围盒中线向下打一次（地下层从顶部打会先打到天花板）
        if (World)
        {
            FHitResult Hit;
            FCollisionQueryParams Params(FName(TEXT("RuinsSquadEdgeGround")), false);
            const float FromZ = (Bounds.Min.Z + Bounds.Max.Z) * 0.5f;
            const FVector From(Point.X, Point.Y, FromZ);
            const FVector To(Point.X, Point.Y, Bounds.Min.Z - 500.f);
            if (World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
            {
                Point.Z = Hit.ImpactPoint.Z;
                return true;
            }
        }
        return false;
    }

    /** 生成一个临时巡逻点（运行时 Actor）：隐藏、无碰撞、非闭环，队伍离场时由调度器 Destroy */
    ARuinsPatrolPoint* SpawnTempPoint(UWorld* World, ULevel* Level, const FVector& Location, int32 Order)
    {
        FActorSpawnParameters Params;
        Params.OverrideLevel = Level;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ARuinsPatrolPoint* Point = World->SpawnActor<ARuinsPatrolPoint>(Location, FRotator::ZeroRotator, Params);
        if (!Point)
        {
            // 子关卡不接受运行时 Actor 时退回持久层：点位只是数据载体，放哪层都能读到世界坐标
            Params.OverrideLevel = nullptr;
            Point = World->SpawnActor<ARuinsPatrolPoint>(Location, FRotator::ZeroRotator, Params);
        }
        if (!Point) return nullptr;

        Point->Route = NAME_None;
        Point->Order = Order;
        Point->bClosedLoop = false;      // 开放路线：走到最后一个点就是"出图"，不许折返
        Point->GuardCount = 1;
        Point->SetActorHiddenInGame(true);
        Point->SetActorEnableCollision(false);
        return Point;
    }
}

bool ARuinsSquadDirector::TickEdgeTransit(float DeltaSeconds)
{
    if (GRuinsSquadMode <= 0) return false;

    if (!bEdgeModeLogged)
    {
        bEdgeModeLogged = true;
        UE_LOG(LogTemp, Display, TEXT("[Squad] 模式：边缘过境（Ruins.SquadMode=%d，每 %.1f 秒一支，上限 地表%d/地下%d）"),
            GRuinsSquadMode, GRuinsSquadSpawnInterval, SurfaceCap, DungeonCap);
    }

    // ① 冻结推进：每帧调用；内部按 Ruins.SquadFrozenInterval（默认 0.2s）批量位移，
    //    平均速度仍是"步行速度 × 经过时间"。被 AI 移动 LOD 关掉 Movement 的队伍照样沿路径走，
    //    否则永远到不了另一个边缘、名额会被冻在半路的队伍占满。
    TickFrozenAdvance(DeltaSeconds);

    // ② 到边离场：每帧判。**不看** LOD 状态——冻结中的队伍走到终点同样要能离场。
    TickExitDespawn();

    // ③ 错峰生成：每过一个间隔只尝试"一支"；从 0 逐步补到上限，不一次刷满。
    SpawnTimer -= DeltaSeconds;
    if (SpawnTimer > 0.f) return true;
    SpawnTimer = FMath::Max(1.f, GRuinsSquadSpawnInterval);

    // 挑"填充率最低"的一层（地表 30 / 地下 12 按比例摊，不会先把地表刷满再刷地下）
    int32 BestLayer = -1;
    float BestFill = 2.f;
    for (int32 i = 0; i < Levels.Num(); ++i)
    {
        const int32 Cap = Levels[i].bDungeon ? DungeonCap : SurfaceCap;
        const int32 Alive = CountAlive(Levels[i].bDungeon);
        if (Alive >= Cap) continue;
        const float Fill = (Cap > 0) ? (float)Alive / (float)Cap : 1.f;
        if (Fill < BestFill)
        {
            BestFill = Fill;
            BestLayer = i;
        }
    }
    if (BestLayer < 0) return true;   // 两层都满：等离场/死亡腾名额

    if (!TrySpawnEdgeSquad(Levels[BestLayer].bDungeon))
    {
        SpawnTimer = 1.f;             // 本层这次没刷出来（导航/路径未就绪）→ 1 秒后再试，不空等一个完整间隔
    }
    return true;
}

bool ARuinsSquadDirector::TrySpawnEdgeSquad(bool bDungeon)
{
    UWorld* World = GetWorld();
    if (!World) return false;
    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;

    for (FLevelRoutes& Layer : Levels)
    {
        if (Layer.bDungeon != bDungeon) continue;
        ULevel* Level = Layer.Level.Get();
        if (!Level) continue;

        if (!Layer.bBoundsReady)
        {
            CacheLevelBounds(Layer);
        }
        if (!Layer.Bounds.IsValid)
        {
            if (!Layer.bBoundsWarned)
            {
                Layer.bBoundsWarned = true;
                UE_LOG(LogTemp, Warning, TEXT("[Squad] 边缘生成：%s 层拿不到可走范围，跳过（上层地图/子关卡可能还没加载好）"),
                    bDungeon ? TEXT("地下") : TEXT("地表"));
            }
            continue;
        }

        // ---- 1) 随机边缘 → 随机另一边缘（≥ 对角线 40%），中间 3~5 个抖动点 ----
        FRandomStream Stream((int32)(FMath::Rand() ^ (int32)(FPlatformTime::Cycles() & 0x7fffffff)));
        TArray<FVector> RawPath;
        int32 StartEdge = -1;
        int32 DestEdge = -1;
        if (!FRuinsSquadTransit::BuildRawPath(Layer.Bounds, Stream, RawPath, StartEdge, DestEdge))
        {
            continue;
        }

        // ---- 2) 导航吸附：端点失败保留原点（允许退化，不放弃生成）；中间点失败就丢弃这一点 ----
        TArray<FVector> Path;
        Path.Reserve(RawPath.Num());
        FVector StartPoint = RawPath[0];
        ProjectEdgePoint(NavSys, NavData, World, Layer.Bounds, StartPoint);
        Path.Add(StartPoint);
        for (int32 i = 1; i < RawPath.Num() - 1; ++i)
        {
            FVector MidPoint = RawPath[i];
            if (ProjectEdgePoint(NavSys, NavData, World, Layer.Bounds, MidPoint))
            {
                Path.Add(MidPoint);
            }
        }
        FVector EndPoint = RawPath.Last();
        ProjectEdgePoint(NavSys, NavData, World, Layer.Bounds, EndPoint);
        Path.Add(EndPoint);
        if (Path.Num() < 2) continue;

        // ---- 3) 用 ARuinsPatrolPoint 落地：运行时临时点位，bClosedLoop=false，离场时销毁 ----
        TArray<ARuinsPatrolPoint*> TempPoints;
        TempPoints.Reserve(Path.Num());
        for (int32 i = 0; i < Path.Num(); ++i)
        {
            if (ARuinsPatrolPoint* Point = SpawnTempPoint(World, Level, Path[i], i))
            {
                TempPoints.Add(Point);
                // 记账（2026-12-10）：生成即登记，离场/全灭/清账时由 DestroyTempPoint 记销毁 ——
                // 累计生成 == 累计销毁 + 当前 这条守恒就是"有没有漏"的唯一判据。
                RegisterTempPoint(Point);
            }
        }
        if (TempPoints.Num() < 2)
        {
            for (ARuinsPatrolPoint* Point : TempPoints)
            {
                DestroyTempPoint(Point);
            }
            continue;
        }

        // ---- 4) 按编制刷一支：所有成员从起点侧一起进场，共享同一条路径 ----
        const float Roll = Stream.FRand();
        const int32 Strength = (Roll < 0.7f) ? 1 : ((Roll < 0.9f) ? 2 : 3);
        const int32 Cap = bDungeon ? DungeonCap : SurfaceCap;
        const int32 Room = Cap - CountAlive(bDungeon);
        TArray<AEnemyCharacter*> Members;
        // 强力型：每 HeavyEveryNRoutes 支边缘队带一只（挂在队头压阵）
        const bool bWithHeavy = ((Layer.EdgeSerial + 1) % FRuinsSquadBuilder::HeavyEveryNRoutes) == 0;
        const int32 Built = FRuinsSquadBuilder::BuildSquadOnPath(Level, TempPoints, Strength, Members, Room, bWithHeavy);
        if (Built <= 0)
        {
            for (ARuinsPatrolPoint* Point : TempPoints)
            {
                DestroyTempPoint(Point);
            }
            continue;
        }

        FSquad Squad;
        Squad.Points = TempPoints;
        Squad.bDungeon = bDungeon;
        Squad.bTransit = true;          // 走到终点可以离场
        Squad.bEdgeTransit = true;      // 本次的临时点位由调度器负责销毁
        Squad.SpawnEdge = StartEdge;
        Squad.DestEdge = DestEdge;
        Squad.SpawnTimeSeconds = World->GetTimeSeconds();
        Squad.RouteName = FName(*FString::Printf(TEXT("%s边缘队%d"),
            bDungeon ? TEXT("地下") : TEXT("地表"), ++Layer.EdgeSerial));
        for (AEnemyCharacter* Member : Members)
        {
            Squad.Members.Add(Member);
        }

        const FVector& Spawn = Path[0];
        const FVector& Destination = Path.Last();
        UE_LOG(LogTemp, Display, TEXT("[Squad] 边缘生成 %s：从 %s 边缘 (%.0f, %.0f) → %s 边缘 (%.0f, %.0f)，路径 %d 点（%d 只%s）"),
            *Squad.RouteName.ToString(), FRuinsSquadTransit::EdgeName(StartEdge), Spawn.X, Spawn.Y,
            FRuinsSquadTransit::EdgeName(DestEdge), Destination.X, Destination.Y, Path.Num(), Built, bWithHeavy ? TEXT("，含强力型") : TEXT(""));
        PushSquadEvent(FString::Printf(TEXT("边缘生成 %s（%d 只）"), *Squad.RouteName.ToString(), Built));

        Squads.Add(MoveTemp(Squad));
        return true;
    }
    return false;
}

void ARuinsSquadDirector::CacheLevelBounds(FLevelRoutes& Layer)
{
    // 先标"未就绪"：拿不到有效范围就留待下次再算（子关卡可能还没加载完），
    // 只有算到有效的包围盒才置 true —— 否则一次失败的缓存会让这一层永远不刷。
    Layer.bBoundsReady = false;
    Layer.Bounds = FBox(ForceInit);

    UWorld* World = GetWorld();
    UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
    ULevel* Level = Layer.Level.Get();

    FBox Box(ForceInit);
    if (NavSys && Level)
    {
        // 优先用导航系统给这一层的可走范围（只覆盖导航相关 Actor，天然排除天空球/装饰体）
        Box = NavSys->GetLevelBounds(Level);
    }

    // 退化 1：整张图的世界包围盒（保留本层的 Z 区间，XY 用全局的）
    if (!Box.IsValid || Box.GetSize().X < 1000.f || Box.GetSize().Y < 1000.f)
    {
        const FBox WorldBox = NavSys ? NavSys->GetWorldBounds() : FBox(ForceInit);
        if (WorldBox.IsValid && WorldBox.GetSize().X > 1000.f && WorldBox.GetSize().Y > 1000.f)
        {
            Box = FBox(
                FVector(WorldBox.Min.X, WorldBox.Min.Y, Box.IsValid ? Box.Min.Z : WorldBox.Min.Z),
                FVector(WorldBox.Max.X, WorldBox.Max.Y, Box.IsValid ? Box.Max.Z : WorldBox.Max.Z));
        }
    }

    // 退化 2：本层所有 Actor 的包围盒（最后兜底；只在导航/世界包围盒都拿不到时走）
    if (!Box.IsValid && Level)
    {
        FBox ActorBox(ForceInit);
        for (AActor* Actor : Level->Actors)
        {
            if (!IsValid(Actor) || Actor->IsActorBeingDestroyed()) continue;
            ActorBox += Actor->GetComponentsBoundingBox(/*bNonColliding*/ false);
        }
        Box = ActorBox;
    }

    Layer.Bounds = Box;
    Layer.bBoundsReady = (Box.IsValid != 0);
    if (Box.IsValid)
    {
        const FVector Size = Box.GetSize();
        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 可走范围（缓存）：X %.0f~%.0f、Y %.0f~%.0f、Z %.0f~%.0f（%.0f×%.0f 米）"),
            Layer.bDungeon ? TEXT("地下") : TEXT("地表"),
            Box.Min.X, Box.Max.X, Box.Min.Y, Box.Max.Y, Box.Min.Z, Box.Max.Z,
            Size.X / 100.f, Size.Y / 100.f);
    }
}

