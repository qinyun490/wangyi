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
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "Systems/RuinsPerfStats.h"

namespace
{
    // 导航吸附范围：边缘取样点常落在导航网格外沿，XY 给足 10 米才能吸到里侧的可走面
    const FVector EdgeProjectExtent(1000.f, 1000.f, 400.f);
    // 路径点自由空间检查：胶囊中心 = 地面点 + 半高(88) + 贴地余量(2)
    constexpr float EdgeCapsuleCenterLiftCm = 90.f;

    /** 2026-12-23 贴地：以玩家所在高度为参照向下打一条 WorldStatic 射线，把点落到地面。
     *  防 ProjectPointToNavigation 在多层地形里飘到屋顶/上层平台 —— 之前路径点 Z 取包围盒中点，怪物就在天上飞。 */
    bool SnapPointToGround(UWorld* World, FVector& InOutPoint, float RefZ)
    {
        if (!World) return false;
        FCollisionObjectQueryParams ObjParams;
        ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(MJSquadGroundSnap), false);
        FHitResult Hit;
        const FVector Start(InOutPoint.X, InOutPoint.Y, RefZ + 120.f);
        const FVector End(InOutPoint.X, InOutPoint.Y, RefZ - 500.f);
        if (World->LineTraceSingleByObjectType(Hit, Start, End, ObjParams, Params))
        {
            InOutPoint.Z = Hit.Location.Z;
            return true;
        }
        return false;
    }
    /** 方向 → 最近的边名（日志里给出生/目的地一个直观方位；动态加载后不再是地图四边） */
    int32 EdgeFromDirection(const FVector& Direction)
    {
        if (FMath::Abs(Direction.X) >= FMath::Abs(Direction.Y))
        {
            return Direction.X >= 0.f ? FRuinsSquadTransit::East : FRuinsSquadTransit::West;
        }
        return Direction.Y >= 0.f ? FRuinsSquadTransit::North : FRuinsSquadTransit::South;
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
    //    平均速度仍是"步行速度 × 经过时间"。只服务非边缘队（边缘过境队已改由 ①.2 直驱行进）。
    TickFrozenAdvance(DeltaSeconds);

    // ①.2 调度器直驱行进（2026-12-21 治"原地打转"）：边缘过境队非战斗时沿路径按弧长推进（队头 + 队形），
    //     战斗时交回真实移动；脱战后从当前位置重新锚到最近路径段继续走。
    TickMarchEdgeSquads(DeltaSeconds);

    // ①.5 动态加载卸载（L0 2026-12-16）：任一成员离玩家 > Ruins.UnloadRadius → 整队卸载。
    //      每帧判、**不看 LOD 是否冻结**：冻结推进只负责 LoadRadius 外、Unload 内那段。
    TickUnloadFarSquads();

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

    // 动态加载（L0 2026-12-16）：所有取样都以玩家为圆心；没有玩家 pawn 就不生成。
    APlayerController* PC = World->GetFirstPlayerController();
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player)
    {
        UE_LOG(LogTemp, Verbose, TEXT("[Squad] 边缘生成：玩家 pawn 不存在（死亡/未就绪），本拍跳过"));
        return false;
    }
    const FVector PlayerLocation = Player->GetActorLocation();

    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
    if (!NavSys || !NavData) return false;

    // 采样区间 [SpawnMinDistance, LoadRadius]；若临时把 LoadRadius 压到 <= SpawnMinDistance（验收卸载用的紧配置），
    // 下限退到 LoadRadius 的一半，保证仍能在加载圈内取样而不是一只都不刷。
    const float SampleMax = FMath::Max(GRuinsLoadRadius, 1.f);
    const float SampleMin = (GRuinsSpawnMinDistance >= SampleMax) ? SampleMax * 0.5f : FMath::Max(0.f, GRuinsSpawnMinDistance);

    // 2026-12-24：路径点/预检的自由空间检查忽略同类怪物（它们只是"路过的队伍"，不是墙）
    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
    {
        if (IsValid(*It))
        {
            IgnoredEnemies.Add(*It);
        }
    }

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
        const float RefZ = PlayerLocation.Z;   // 以玩家所在高度为基准（不能用包围盒 Z 中点：高低落差大，中点悬在半空）

        // ---- 1) 玩家附近取样：出生点/目的地在 [SpawnMinDistance, LoadRadius] 内、方向相对（≥120°） ----
        FRandomStream Stream((int32)(FMath::Rand() ^ (int32)(FPlatformTime::Cycles() & 0x7fffffff)));
        TArray<FVector> RawPath;
        if (!FRuinsSquadTransit::BuildPlayerCenteredPath(PlayerLocation, SampleMin, SampleMax, Stream, RawPath))
        {
            continue;
        }

        // ---- 2) 导航吸附（在玩家高度平面附近）→ 再向下贴地；端点吸不上/落到别的楼层就放弃本次，中间点失败就丢弃 ----
        auto ResolvePoint = [&](const FVector& Candidate, FVector& Out) -> bool
        {
            FVector Query = Candidate;
            Query.Z = RefZ;
            FNavLocation Projected;
            if (!NavSys->ProjectPointToNavigation(Query, Projected, EdgeProjectExtent, NavData)) return false;
            Out = Projected.Location;
            if (!SnapPointToGround(World, Out, RefZ)) return false;   // 打不到地面 = 不可走
            if (FMath::Abs(Out.Z - RefZ) > 400.f) return false;       // 离玩家楼层太远 → 吸到上层/屋顶了，宁可放弃
            // 2026-12-24 出生点/路点必须是自由空间：标准胶囊落在点上不得与建筑/动态体重叠（端点失败=放弃本次重采样）
            return IsMarchCapsuleFree(World, FVector(Out.X, Out.Y, Out.Z + EdgeCapsuleCenterLiftCm), nullptr, &IgnoredEnemies);
        };

        TArray<FVector> Path;
        Path.Reserve(RawPath.Num());
        FVector StartPoint;
        if (!ResolvePoint(RawPath[0], StartPoint)) continue;
        const float StartDist = FVector::Dist2D(StartPoint, PlayerLocation);
        if (StartDist < SampleMin || StartDist > SampleMax) continue;
        Path.Add(StartPoint);

        for (int32 i = 1; i < RawPath.Num() - 1; ++i)
        {
            FVector MidPoint;
            if (ResolvePoint(RawPath[i], MidPoint))
            {
                Path.Add(MidPoint);
            }
        }

        FVector EndPoint;
        if (!ResolvePoint(RawPath.Last(), EndPoint)) continue;
        const float EndDist = FVector::Dist2D(EndPoint, PlayerLocation);
        if (EndDist < SampleMin || EndDist > SampleMax) continue;
        Path.Add(EndPoint);
        if (Path.Num() < 2) continue;

        // ---- 2.5) 路径段胶囊预检（2026-12-24 加强）：逐段胶囊扫掠；被挡先试中点 V 形绕行、再试整段横向偏移
        //          （最大 ±1200cm），修正点同样贴地且在自由空间。整条路径一段都过不去就丢弃本次（下一拍重采样）；
        //          有可走段的路径保留，未修正段由运行时"候选方向扫掠 + 被挡不推进弧长"兜底（绝不穿墙）。 ----
        int32 RepairedSegments = 0;
        int32 UnrepairedSegments = 0;
        RepairMarchPath(World, Path, 34.f, 88.f, RepairedSegments, UnrepairedSegments);
        if (Path.Num() < 2) continue;
        const int32 TotalRepairSegments = Path.Num() - 1;
        if (RepairedSegments > 0 || UnrepairedSegments > 0)
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad] 路径预检（胶囊扫掠）：修正 %d 段、未修正 %d 段、最终 %d 点"),
                RepairedSegments, UnrepairedSegments, Path.Num());
        }
        if (UnrepairedSegments > 0)
        {
            // 2026-12-24：没修好的段运行时只能靠局部绕行，长墙/大建筑绕不过去 → 整队卡在墙前（实测 0 离场）。
            // 现在只要还有未修正段就丢弃本次生成并重采样，保证上路的路径每一段都胶囊可通行。
            UE_LOG(LogTemp, Display, TEXT("[Squad] 路径预检：%d/%d 段未修正 → 丢弃本次生成并重采样"),
                UnrepairedSegments, TotalRepairSegments);
            continue;
        }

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

        const int32 StartEdge = EdgeFromDirection(StartPoint - PlayerLocation);
        const int32 DestEdge = EdgeFromDirection(EndPoint - PlayerLocation);

        FSquad Squad;
        Squad.Points = TempPoints;
        Squad.bDungeon = bDungeon;
        Squad.bTransit = true;          // 走到终点可以离场
        Squad.bEdgeTransit = true;      // 本次的临时点位由调度器负责销毁
        Squad.SpawnEdge = StartEdge;
        Squad.DestEdge = DestEdge;
        Squad.SpawnTimeSeconds = World->GetTimeSeconds();
        Squad.MarchPathRepairCount = RepairedSegments;
        Squad.MarchPathUnrepairedCount = UnrepairedSegments;
        Squad.RouteName = FName(*FString::Printf(TEXT("%s边缘队%d"),
            bDungeon ? TEXT("地下") : TEXT("地表"), ++Layer.EdgeSerial));
        for (AEnemyCharacter* Member : Members)
        {
            // 生成当帧就交给调度器直驱（关 CharacterMovement）：避免首帧 CharacterMovement 自己挤墙/被判卡住
            if (IsValid(Member)) Member->SetSchedulerDriven(true);
            Squad.Members.Add(Member);
        }

        const FVector& Spawn = Path[0];
        const FVector& Destination = Path.Last();
        UE_LOG(LogTemp, Display, TEXT("[Squad] 边缘生成 %s：从 %s 侧 (%.0f, %.0f)（距玩家 %.0fm/Z=%.0f，允许 %.0f~%.0fm）→ %s 侧 (%.0f, %.0f)（距玩家 %.0fm/Z=%.0f），路径 %d 点（%d 只%s）"),
            *Squad.RouteName.ToString(), FRuinsSquadTransit::EdgeName(StartEdge), Spawn.X, Spawn.Y,
            StartDist / 100.f, Spawn.Z, SampleMin / 100.f, SampleMax / 100.f,
            FRuinsSquadTransit::EdgeName(DestEdge), Destination.X, Destination.Y, EndDist / 100.f, Destination.Z,
            Path.Num(), Built, bWithHeavy ? TEXT("，含强力型") : TEXT(""));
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

