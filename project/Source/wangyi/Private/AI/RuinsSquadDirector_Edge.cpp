// 系统：刷怪 / 职责：边缘过境实现——在离玩家最近的地图边界生成一支、临时路点落地、被 LOD 冻结时沿路径廉价推进、走到对侧地图边界才离场并清理临时点位 / 信号：无 / 方法：TickEdgeTransit, TrySpawnEdgeSquad, PickEdgeLayerForPlayer, CountEdgeSquads, CacheLevelBounds, TickFrozenAdvance, TickExitDespawn, ReleaseSquadPoints, RemoveEmptySquads, EndPlay / 依赖：ARuinsSquadDirector, FRuinsSquadTransit, FRuinsSquadBuilder, ARuinsPatrolPoint, AEnemyCharacter, AMJEnemyBase, UNavigationSystemV1
// 挂载场景：ARuinsSquadDirector::Tick 每帧调用（Ruins.SquadMode=1）；2026-12-29 起不再按玩家距离卸载边缘队（走到目的地边界才离场）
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
#include "NavigationPath.h"
#include "Systems/RuinsPerfStats.h"
namespace
{
    // 导航吸附范围：边界取样点常落在导航网格外沿，XY 给足 10 米才能吸到里侧的可走面
    const FVector EdgeProjectExtent(1000.f, 1000.f, 400.f);
    // 路径点自由空间检查：胶囊中心 = 地面点 + 半高(88) + 贴地余量(2)
    constexpr float EdgeCapsuleCenterLiftCm = 90.f;
    // 预检失败会每 1 秒重试一次：日志限频到 5 秒一条，避免刷屏
    double GLastEdgeRepairLogTime = -1000.0;

    /** 2026-12-23 贴地：以导航投影高度为参照向下打一条 WorldStatic 射线，把点落到地面。
     *  防 ProjectPointToNavigation 在多层地形里飘到屋顶/上层平台。 */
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
        UE_LOG(LogTemp, Display, TEXT("[Squad] 模式：边缘过境（Ruins.SquadMode=%d，每 %.1f 秒一队，最多 %d 队，小怪队 %d 人、首领概率 %.0f%%）"),
            GRuinsSquadMode, GRuinsSquadSpawnInterval, GRuinsSquadMaxCount, GRuinsSquadNormalSize, GRuinsSquadBossChance * 100.f);
    }
    // ① 冻结推进（只服务非边缘队）；①.2 直驱行进（边缘队非战斗时沿路径摆位）
    TickFrozenAdvance(DeltaSeconds);
    TickMarchEdgeSquads(DeltaSeconds);
    // ①.5 不再按玩家距离卸载边缘队：中途玩家远离不销毁，走到目的地边界才由 TickExitDespawn 离场
    TickExitDespawn();
    // ② 刷新时钟：满员时继续走、到 0 停住；名额腾出后下一帧立即补一队（不空等一个完整间隔）
    SpawnTimer = FRuinsSquadTransit::AdvanceSpawnClock(SpawnTimer, DeltaSeconds);
    if (SpawnTimer > 0.f) return true;
    if (!FRuinsSquadTransit::CanSpawnEdgeSquad(CountEdgeSquads(), GRuinsSquadMaxCount)) return true;
    // ③ 优先玩家所在层（玩家 Z 最接近该层可走范围）；无玩家 pawn（死亡/未就绪）跳过
    APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player)
    {
        UE_LOG(LogTemp, Verbose, TEXT("[Squad] 边缘生成：玩家 pawn 不存在（死亡/未就绪），本拍跳过"));
        SpawnTimer = 1.f;
        return true;
    }
    const int32 LayerIndex = PickEdgeLayerForPlayer(Player->GetActorLocation());
    if (LayerIndex < 0)
    {
        SpawnTimer = 1.f;
        return true;
    }
    if (!TrySpawnEdgeSquad(LayerIndex))
    {
        SpawnTimer = 1.f;             // 本层这次没刷出来（导航/路径未就绪）→ 1 秒后再试，不空等一个完整间隔
    }
    else
    {
        SpawnTimer = FMath::Max(1.f, GRuinsSquadSpawnInterval);
    }
    return true;
}
int32 ARuinsSquadDirector::CountEdgeSquads() const
{
    // 活着的边缘队：有至少一只存活成员才算（全灭后立刻腾出名额）；地表/地下、两种队型合并计数
    int32 Count = 0;
    for (const FSquad& Squad : Squads)
    {
        if (!Squad.bEdgeTransit) continue;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            const AEnemyCharacter* Enemy = Member.Get();
            if (IsValid(Enemy) && Enemy->Health > 0.f && !Enemy->IsDying())
            {
                ++Count;
                break;
            }
        }
    }
    return Count;
}

int32 ARuinsSquadDirector::PickEdgeLayerForPlayer(const FVector& PlayerLocation)
{
    int32 BestLayer = -1;
    float BestDistance = FLT_MAX;
    for (int32 i = 0; i < Levels.Num(); ++i)
    {
        FLevelRoutes& Layer = Levels[i];
        if (!Layer.bBoundsReady)
        {
            CacheLevelBounds(Layer);
        }
        if (!Layer.Bounds.IsValid) continue;

        // 玩家 Z 落在这层的可走高度内 → 距离 0；否则取到区间最近的垂直距离
        float Distance = 0.f;
        if (PlayerLocation.Z < Layer.Bounds.Min.Z)
        {
            Distance = Layer.Bounds.Min.Z - PlayerLocation.Z;
        }
        else if (PlayerLocation.Z > Layer.Bounds.Max.Z)
        {
            Distance = PlayerLocation.Z - Layer.Bounds.Max.Z;
        }
        if (Distance < BestDistance)
        {
            BestDistance = Distance;
            BestLayer = i;
        }
    }
    return BestLayer;
}
bool ARuinsSquadDirector::TrySpawnEdgeSquad(int32 LayerIndex)
{
    UWorld* World = GetWorld();
    if (!World || !Levels.IsValidIndex(LayerIndex)) return false;

    FLevelRoutes& Layer = Levels[LayerIndex];
    ULevel* Level = Layer.Level.Get();
    if (!Level) return false;
    const bool bDungeon = Layer.bDungeon;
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
        return false;
    }

    APlayerController* PC = World->GetFirstPlayerController();
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player) return false;
    const FVector PlayerLocation = Player->GetActorLocation();

    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
    if (!NavSys || !NavData) return false;

    // 2026-12-24：路径点/预检的自由空间检查忽略同类怪物（它们只是"路过的队伍"，不是墙）
    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
    {
        if (IsValid(*It)) IgnoredEnemies.Add(*It);
    }

    // ---- 1) 边界取样：出生边 = 离玩家最近的地图边界，目的地 = 对侧边界 ----
    FRandomStream Stream((int32)(FMath::Rand() ^ (int32)(FPlatformTime::Cycles() & 0x7fffffff)));
    TArray<FVector> RawPath;
    int32 StartEdge = -1;
    int32 DestEdge = -1;
    if (!FRuinsSquadTransit::BuildBoundaryPath(Layer.Bounds, PlayerLocation, Stream, RawPath, StartEdge, DestEdge))
    {
        return false;
    }

    // ---- 2) 边界端点导航吸附 → 再向下贴地；端点吸不上/落到别的楼层就放弃本次 ----
    // 投影 Z 范围给到本层高度（山坡/高低差），仍要求落点 Z 在本层可走范围内
    const FVector ProjectExtent(EdgeProjectExtent.X, EdgeProjectExtent.Y,
        FMath::Max(EdgeProjectExtent.Z, Layer.Bounds.GetSize().Z));
    auto ResolvePoint = [&](const FVector& Candidate, FVector& Out) -> bool
    {
        FVector Query = Candidate;
        Query.Z = PlayerLocation.Z;
        FNavLocation Projected;
        if (!NavSys->ProjectPointToNavigation(Query, Projected, ProjectExtent, NavData)) return false;
        Out = Projected.Location;
        if (!SnapPointToGround(World, Out, Projected.Location.Z)) return false;   // 打不到地面 = 不可走
        if (Out.Z < Layer.Bounds.Min.Z - 400.f || Out.Z > Layer.Bounds.Max.Z + 400.f) return false;
        // 出生点/路点必须是自由空间：标准胶囊落在点上不得与建筑/动态体重叠
        return IsMarchCapsuleFree(World, FVector(Out.X, Out.Y, Out.Z + EdgeCapsuleCenterLiftCm), nullptr, &IgnoredEnemies);
    };

    FVector StartPoint;
    if (!ResolvePoint(RawPath[0], StartPoint)) return false;
    FVector EndPoint;
    if (!ResolvePoint(RawPath.Last(), EndPoint)) return false;

    // 长距离横穿不能靠"直线走廊 + 局部绕行"：实测整段穿建筑修不完。改用导航系统求一条可走路径；
    // 导航只给出部分路径（导航网格不连通）时，用它当前能走到的前缀 + 目的地，再交给下面逐段预检。
    UNavigationPath* NavPath = UNavigationSystemV1::FindPathToLocationSynchronously(World, StartPoint, EndPoint, nullptr);
    if (!NavPath || NavPath->PathPoints.Num() < 2) return false;
    TArray<FVector> Path = NavPath->PathPoints;
    if (NavPath->IsPartial()) Path.Add(EndPoint);
    Path[0] = StartPoint;
    Path.Last() = EndPoint;
    // 2.2) 导航点贴地/同层化（2026-12-30）：导航 Z 可能悬空/落别的楼层，运行时却按地面，预检会按错高度放行。
    int32 GroundAdjusted = 0, GroundDropped = 0;
    float GroundMaxDelta = 0.f;
    FRuinsSquadTransit::CanonicalizeGroundPath(World, Path, GRuinsSquadPathMaxStepZ,
        Layer.Bounds.Min.Z, Layer.Bounds.Max.Z, GroundAdjusted, GroundDropped, GroundMaxDelta);

    // 2.5) 路径段胶囊预检：逐段扫掠；被挡先试中点 V 形绕行、再试整段横向偏移；有未修正段就丢弃重采样。
    int32 RepairedSegments = 0, UnrepairedSegments = 0;
    RepairMarchPath(World, Path, 34.f, 88.f, RepairedSegments, UnrepairedSegments);
    if (Path.Num() < 2) return false;
    const double Now = World->GetTimeSeconds();
    if ((RepairedSegments > 0 || UnrepairedSegments > 0 || GroundAdjusted > 0 || GroundDropped > 0)
        && (Now - GLastEdgeRepairLogTime) >= 5.0)
    {
        GLastEdgeRepairLogTime = Now;
        if (GroundAdjusted > 0 || GroundDropped > 0)
        {
            UE_LOG(LogTemp, Display, TEXT("[Squad] 导航路径贴地：修正 %d 点、丢弃跨层 %d 点、最大 Z 偏差 %.0fcm（按上一贴地点同层取地面）"),
                GroundAdjusted, GroundDropped, GroundMaxDelta);
        }
        UE_LOG(LogTemp, Display, TEXT("[Squad] 路径预检（胶囊扫掠）：修正 %d 段、未修正 %d 段、最终 %d 点"),
            RepairedSegments, UnrepairedSegments, Path.Num());
        if (UnrepairedSegments > 0)
            UE_LOG(LogTemp, Display, TEXT("[Squad] 路径预检：%d/%d 段未修正 → 丢弃本次生成并重采样"),
                UnrepairedSegments, Path.Num() - 1);
    }
    if (UnrepairedSegments > 0) return false;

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
        return false;
    }

    // ---- 4) 按两种队型刷一支：每次刷新独立掷骰（10% 首领队），全部从起点侧一起进场 ----
    const FRuinsSquadBuilder::ESquadKind Kind = FRuinsSquadBuilder::RollEdgeSquadKind(GRuinsSquadBossChance, Stream);
    const bool bBoss = (Kind == FRuinsSquadBuilder::ESquadKind::Boss);
    TArray<AEnemyCharacter*> Members;
    const int32 Built = FRuinsSquadBuilder::BuildEdgeSquadOnPath(Level, TempPoints, Kind, GRuinsSquadNormalSize,
        Stream, Members, MAX_int32);
    if (Built <= 0)
    {
        for (ARuinsPatrolPoint* Point : TempPoints)
        {
            DestroyTempPoint(Point);
        }
        return false;
    }

    FSquad Squad;
    Squad.Points = TempPoints;
    Squad.bDungeon = bDungeon;
    Squad.bTransit = true;          // 走到终点可以离场
    Squad.bEdgeTransit = true;      // 本次的临时点位由调度器负责销毁
    Squad.bBossSquad = bBoss;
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
    const float StartDist = FVector::Dist2D(Spawn, PlayerLocation);
    const float EndDist = FVector::Dist2D(Destination, PlayerLocation);
    UE_LOG(LogTemp, Display, TEXT("[Squad] 边缘生成 %s：队型=%s，成员 %d 只，从 %s 边界 (%.0f, %.0f)（距玩家 %.0fm）→ %s 边界 (%.0f, %.0f)（距玩家 %.0fm），路径 %d 点，领队=%s"),
        *Squad.RouteName.ToString(), bBoss ? TEXT("首领") : TEXT("小怪"), Built,
        FRuinsSquadTransit::EdgeName(StartEdge), Spawn.X, Spawn.Y, StartDist / 100.f,
        FRuinsSquadTransit::EdgeName(DestEdge), Destination.X, Destination.Y, EndDist / 100.f,
        Path.Num(), Members.Num() > 0 ? *GetNameSafe(Members[0]) : TEXT("<无>"));
    PushSquadEvent(FString::Printf(TEXT("边缘生成 %s（%s %d 只）"), *Squad.RouteName.ToString(),
        bBoss ? TEXT("首领") : TEXT("小怪"), Built));

    Squads.Add(MoveTemp(Squad));
    return true;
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
