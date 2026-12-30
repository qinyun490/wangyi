// 系统：玩法 / 职责：怪物据点导演的入口——CVar、等待谜题就绪、容器密集簇选址、逐个据点交给 Build/Patrol 两段实现 / 信号：无 / 方法：Tick, EnsureInitialized, TryPickAnchor, BuildStrongholds, LogConfigOnce / 依赖：URuinsPuzzleSubsystem, AExtractionChest, ARuinsMapDoor, ARuinsSquadDirector
// 挂载场景：ARuinsMapGameMode 在子关卡可见后 SpawnActor 一个；一局只初始化一次（幂等）。

#include "Gameplay/RuinsStrongholdDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsSquadDirector.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/RuinsStrongholdCVars.h"
#include "HAL/IConsoleManager.h"

// ==== 可配参数（2026-12-30）====
int32 GRuinsStrongholdEnabled = 1;
static FAutoConsoleVariableRef GRuinsStrongholdEnabledRef(TEXT("Ruins.Stronghold.Enabled"), GRuinsStrongholdEnabled,
    TEXT("怪物据点总开关（1=开，默认；0=不生成任何据点）"), ECVF_Default);
int32 GRuinsStrongholdCount = 3;
static FAutoConsoleVariableRef GRuinsStrongholdCountRef(TEXT("Ruins.Stronghold.Count"), GRuinsStrongholdCount,
    TEXT("每局据点数（默认 3；建议 2~4）"), ECVF_Default);
int32 GRuinsStrongholdChests = 5;
static FAutoConsoleVariableRef GRuinsStrongholdChestsRef(TEXT("Ruins.Stronghold.Chests"), GRuinsStrongholdChests,
    TEXT("每据点宝箱数（默认 5；建议 3~6）"), ECVF_Default);
int32 GRuinsStrongholdGoldPiles = 6;
static FAutoConsoleVariableRef GRuinsStrongholdGoldPilesRef(TEXT("Ruins.Stronghold.GoldPiles"), GRuinsStrongholdGoldPiles,
    TEXT("每据点金币堆数（默认 6；建议 4~8）"), ECVF_Default);
int32 GRuinsStrongholdGuards = 5;
static FAutoConsoleVariableRef GRuinsStrongholdGuardsRef(TEXT("Ruins.Stronghold.Guards"), GRuinsStrongholdGuards,
    TEXT("每据点守卫数（默认 5；建议 4~6；2026-12-30 由 10 减半）"), ECVF_Default);
int32 GRuinsStrongholdGoldAmount = 30;
static FAutoConsoleVariableRef GRuinsStrongholdGoldAmountRef(TEXT("Ruins.Stronghold.GoldAmount"), GRuinsStrongholdGoldAmount,
    TEXT("每堆金币数量（默认 30）"), ECVF_Default);
int32 GRuinsStrongholdChestGold = 45;
static FAutoConsoleVariableRef GRuinsStrongholdChestGoldRef(TEXT("Ruins.Stronghold.ChestGold"), GRuinsStrongholdChestGold,
    TEXT("每个据点箱子的 GoldReward（默认 45，开箱即得金币）"), ECVF_Default);
float GRuinsStrongholdClusterRadius = 2000.f;
static FAutoConsoleVariableRef GRuinsStrongholdClusterRadiusRef(TEXT("Ruins.Stronghold.ClusterRadius"), GRuinsStrongholdClusterRadius,
    TEXT("建筑区近似：容器密集簇半径 cm（默认 2000；本图 6m 半径实测无簇，取 20m 找建筑内多容器）"), ECVF_Default);
int32 GRuinsStrongholdMinContainers = 2;
static FAutoConsoleVariableRef GRuinsStrongholdMinContainersRef(TEXT("Ruins.Stronghold.MinContainers"), GRuinsStrongholdMinContainers,
    TEXT("建筑区近似：簇内至少几个地图容器（默认 2）"), ECVF_Default);
float GRuinsStrongholdMinSeparation = 2500.f;
static FAutoConsoleVariableRef GRuinsStrongholdMinSeparationRef(TEXT("Ruins.Stronghold.MinSeparation"), GRuinsStrongholdMinSeparation,
    TEXT("据点之间最小间距 cm（默认 2500）"), ECVF_Default);
float GRuinsStrongholdPatrolRadius = 1200.f;
static FAutoConsoleVariableRef GRuinsStrongholdPatrolRadiusRef(TEXT("Ruins.Stronghold.PatrolRadius"), GRuinsStrongholdPatrolRadius,
    TEXT("据点巡逻环半径 cm（默认 1200）"), ECVF_Default);
float GRuinsStrongholdGuardSpeed = 220.f;
static FAutoConsoleVariableRef GRuinsStrongholdGuardSpeedRef(TEXT("Ruins.Stronghold.GuardSpeed"), GRuinsStrongholdGuardSpeed,
    TEXT("守卫巡逻速度 cm/s（默认 220）"), ECVF_Default);
float GRuinsStrongholdLootRadius = 900.f;
static FAutoConsoleVariableRef GRuinsStrongholdLootRadiusRef(TEXT("Ruins.Stronghold.LootRadius"), GRuinsStrongholdLootRadius,
    TEXT("箱子/金币堆围绕据点中心的散布半径 cm（默认 900）"), ECVF_Default);
float GRuinsStrongholdGuardInterval = 0.2f;
static FAutoConsoleVariableRef GRuinsStrongholdGuardIntervalRef(TEXT("Ruins.Stronghold.GuardInterval"), GRuinsStrongholdGuardInterval,
    TEXT("守卫巡逻推进间隔（秒，默认 0.2 = 5Hz；按只累计，累计够才推进这只）"), ECVF_Default);
int32 GRuinsStrongholdGuardsPerFrame = 2;
static FAutoConsoleVariableRef GRuinsStrongholdGuardsPerFrameRef(TEXT("Ruins.Stronghold.GuardsPerFrame"), GRuinsStrongholdGuardsPerFrame,
    TEXT("每帧最多推进几只到点的守卫（分帧错峰，默认 2；<=0 表示不限=旧的整批推进）"), ECVF_Default);
float GRuinsStrongholdFarGuardInterval = 0.8f;
static FAutoConsoleVariableRef GRuinsStrongholdFarGuardIntervalRef(TEXT("Ruins.Stronghold.FarGuardInterval"), GRuinsStrongholdFarGuardInterval,
    TEXT("远离玩家时的守卫推进间隔（秒，默认 0.8；与 GuardInterval 取大，远处降频、近处保持近身手感）"), ECVF_Default);
float GRuinsStrongholdFarDistance = 2500.f;
static FAutoConsoleVariableRef GRuinsStrongholdFarDistanceRef(TEXT("Ruins.Stronghold.FarDistance"), GRuinsStrongholdFarDistance,
    TEXT("守卫距离玩家超过多少 cm 视为远处（默认 2500）；无玩家时按远处处理"), ECVF_Default);
float GRuinsStrongholdAuditInterval = 1.0f;
static FAutoConsoleVariableRef GRuinsStrongholdAuditIntervalRef(TEXT("Ruins.Stronghold.AuditInterval"), GRuinsStrongholdAuditInterval,
    TEXT("据点守卫穿墙审计间隔秒（默认 1.0；0=关）"), ECVF_Default);

namespace
{
    constexpr double StrongholdLogIntervalSeconds = 10.0;
    constexpr double StrongholdInitWaitSeconds = 8.0;
    constexpr float StrongholdExclusionRadius = 1500.f;

    bool IsUsableContainer(const AExtractionChest* Chest)
    {
        if (!IsValid(Chest) || Chest->IsActorBeingDestroyed()) return false;
        if (Chest->ActorHasTag(TEXT("RuinsPuzzleVault")) || Chest->ActorHasTag(TEXT("RuinsStronghold"))) return false;
        if (Chest->GetOwner() && Chest->GetOwner()->IsA<ARuinsCryptexChest>()) return false;
        const ULevel* Level = Chest->GetLevel();
        return !Level || Level->bIsVisible;
    }

    bool NearAny(const FVector& Point, const TArray<FVector>& Others, float Radius)
    {
        for (const FVector& Other : Others)
        {
            if (FVector::Dist2D(Point, Other) < Radius) return true;
        }
        return false;
    }
}

ARuinsStrongholdDirector::ARuinsStrongholdDirector()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.f;
}

void ARuinsStrongholdDirector::LogConfigOnce()
{
    if (bConfigLogged) return;
    bConfigLogged = true;
    UE_LOG(LogTemp, Display, TEXT("[Stronghold] 配置：开关=%d 据点数=%d 箱子=%d 金币堆=%d 守卫=%d 金币堆额=%d 箱子金币=%d 簇半径=%.0f 最少容器=%d 间距=%.0f 巡逻半径=%.0f 巡逻速度=%.0f 散布半径=%.0f"),
        GRuinsStrongholdEnabled, GRuinsStrongholdCount, GRuinsStrongholdChests, GRuinsStrongholdGoldPiles,
        GRuinsStrongholdGuards, GRuinsStrongholdGoldAmount, GRuinsStrongholdChestGold,
        GRuinsStrongholdClusterRadius, GRuinsStrongholdMinContainers, GRuinsStrongholdMinSeparation,
        GRuinsStrongholdPatrolRadius, GRuinsStrongholdGuardSpeed, GRuinsStrongholdLootRadius);
}

bool ARuinsStrongholdDirector::TryPickAnchor(UWorld* World, const TArray<FVector>& ExistingAnchors,
    const TArray<FVector>& Exclusions, const FVector& CandidateCenter, float CandidateZ, FVector& OutAnchor)
{
    if (!World) return false;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(StrongholdAnchor), false);

    // 锚点不放在簇的圆心（那里通常就是箱子本体），在周围 1.5~5m 找一个"贴地 + 胶囊自由"的落点。
    static const float Radii[] = { 0.f, 150.f, 250.f, 350.f, 500.f };
    for (int32 Ring = 0; Ring < UE_ARRAY_COUNT(Radii); ++Ring)
    {
        const int32 Steps = (Ring == 0) ? 1 : 8;
        for (int32 Step = 0; Step < Steps; ++Step)
        {
            const float Angle = (2.f * PI * Step) / static_cast<float>(Steps);
            const FVector Probe(CandidateCenter.X + FMath::Cos(Angle) * Radii[Ring],
                CandidateCenter.Y + FMath::Sin(Angle) * Radii[Ring], CandidateZ);
            FHitResult Hit;
            if (!World->LineTraceSingleByObjectType(Hit, FVector(Probe.X, Probe.Y, CandidateZ + 300.f),
                FVector(Probe.X, Probe.Y, CandidateZ - 500.f), Objects, Params))
            {
                continue;
            }
            if (FMath::Abs(Hit.Location.Z - CandidateZ) > 400.f) continue;
            const FVector Ground = Hit.Location;
            if (NearAny(Ground, Exclusions, StrongholdExclusionRadius)) continue;
            if (NearAny(Ground, ExistingAnchors, GRuinsStrongholdMinSeparation)) continue;
            if (!ARuinsSquadDirector::IsMarchCapsuleFree(World, Ground + FVector(0.f, 0.f, 90.f))) continue;
            OutAnchor = Ground;
            return true;
        }
    }
    return false;
}

bool ARuinsStrongholdDirector::BuildStrongholds()
{
    UWorld* World = GetWorld();
    if (!World) return false;

    TArray<FVector> ContainerPositions;
    for (TActorIterator<AExtractionChest> It(World); It; ++It)
    {
        if (IsUsableContainer(*It)) ContainerPositions.Add(It->GetActorLocation());
    }
    if (ContainerPositions.Num() == 0)
    {
        UE_LOG(LogTemp, Display, TEXT("[Stronghold] 未发现可用地图容器，本局不生成据点"));
        return true;
    }

    TArray<FVector> Exclusions;
    if (URuinsPuzzleSubsystem* Puzzle = World->GetSubsystem<URuinsPuzzleSubsystem>())
    {
        if (const ARuinsCryptexChest* Chest = Puzzle->GetChest()) Exclusions.Add(Chest->GetActorLocation());
    }
    for (TActorIterator<APlayerStart> It(World); It; ++It) Exclusions.Add(It->GetActorLocation());
    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        if (const APawn* Pawn = PC->GetPawn()) Exclusions.Add(Pawn->GetActorLocation());
    }

    TArray<FRuinsStrongholdCluster> Clusters;
    RankContainerClusters(ContainerPositions, FMath::Max(100.f, GRuinsStrongholdClusterRadius),
        FMath::Max(1, GRuinsStrongholdMinContainers), 300.f, Clusters);
    UE_LOG(LogTemp, Display, TEXT("[Stronghold] 建筑区判定：地图容器 %d 个；%.0fcm 内 >=%d 个容器的簇候选 %d 个"),
        ContainerPositions.Num(), GRuinsStrongholdClusterRadius, GRuinsStrongholdMinContainers, Clusters.Num());
    for (int32 Index = 0; Index < Clusters.Num() && Index < 8; ++Index)
    {
        UE_LOG(LogTemp, Display, TEXT("[Stronghold] 候选%d：中心=(%.0f,%.0f,%.0f) 簇内容器=%d"),
            Index + 1, Clusters[Index].Center.X, Clusters[Index].Center.Y, Clusters[Index].Center.Z,
            Clusters[Index].ContainerCount);
    }

    TArray<FVector> Anchors;
    TArray<AActor*> IgnoredEnemies;
    for (TActorIterator<AEnemyCharacter> It(World); It; ++It) IgnoredEnemies.Add(*It);
    FRandomStream Stream(static_cast<int32>(FMath::Rand() ^ static_cast<int32>(FPlatformTime::Cycles() & 0x7fffffff)));

    const int32 Want = FMath::Clamp(GRuinsStrongholdCount, 0, 8);
    for (const FRuinsStrongholdCluster& Cluster : Clusters)
    {
        if (Anchors.Num() >= Want) break;
        if (NearAny(Cluster.Center, Anchors, GRuinsStrongholdMinSeparation)) continue;

        FVector Anchor;
        if (!TryPickAnchor(World, Anchors, Exclusions, Cluster.Center, Cluster.Center.Z, Anchor)) continue;
        ULevel* SpawnLevel = World->GetCurrentLevel();
        for (TActorIterator<AExtractionChest> It(World); It; ++It)
        {
            if (IsUsableContainer(*It) && FVector::Dist2D(It->GetActorLocation(), Cluster.Center) <= GRuinsStrongholdClusterRadius)
            {
                SpawnLevel = It->GetLevel();
                break;
            }
        }

        FStronghold SH;
        SH.Anchor = Anchor;
        SH.Radius = FMath::Clamp(GRuinsStrongholdPatrolRadius, 300.f, 3000.f);
        SH.SourceContainerCount = Cluster.ContainerCount;
        SH.SourceDoorCount = 0;
        for (TActorIterator<ARuinsMapDoor> It(World); It; ++It)
        {
            if (FVector::Dist2D(It->GetActorLocation(), Anchor) <= 2000.f) ++SH.SourceDoorCount;
        }

        // 先建巡逻环（此时还没有据点箱/金币挡路），再让箱子/金币避开环，避免自己把守卫的路堵死。
        if (!BuildPatrolLoop(World, SH, IgnoredEnemies))
        {
            UE_LOG(LogTemp, Warning, TEXT("[Stronghold] 据点候选 (%.0f,%.0f) 找不到可通行巡逻环，跳过"), Anchor.X, Anchor.Y);
            continue;
        }
        const int32 ChestTarget = FMath::Clamp(GRuinsStrongholdChests, 0, 12);
        TArray<FVector> Occupied = ContainerPositions;
        const float LootRadius = FMath::Clamp(GRuinsStrongholdLootRadius, 200.f, 3000.f);
        for (int32 Index = 0; Index < ChestTarget; ++Index)
        {
            SpawnChest(World, SH, Anchor, Occupied, IgnoredEnemies, LootRadius, Index, SH.Loop);
        }
        const int32 GoldTarget = FMath::Clamp(GRuinsStrongholdGoldPiles, 0, 16);
        for (int32 Index = 0; Index < GoldTarget; ++Index)
        {
            SpawnGoldPile(World, SpawnLevel, SH, Anchor, Occupied, IgnoredEnemies, LootRadius, Index,
                FMath::Clamp(GRuinsStrongholdGoldAmount, 1, 9999), SH.Loop);
        }
        for (int32 Index = 0; Index < ChestTarget; ++Index)
        {
            if (SH.Chests.IsValidIndex(Index) && SH.Chests[Index].IsValid())
            {
                SH.ChestGold += SH.Chests[Index]->GoldReward;
            }
        }
        SpawnGuards(World, SpawnLevel, SH, Stream, IgnoredEnemies);
        Strongholds.Add(MoveTemp(SH));
        Anchors.Add(Anchor);

        const FStronghold& Built = Strongholds.Last();
        UE_LOG(LogTemp, Display, TEXT("[Stronghold] 据点%d 生成：中心=(%.0f,%.0f,%.0f) 取法=容器密集簇（%.0fcm 内 %d 个容器、20m 内 %d 扇门）；箱子 %d 个（金币奖励 %d）/ 金币堆 %d 个（共 %d）→ 金币合计 %d；守卫 %d 只（巡逻环 %d 点，%.0fcm，%s）；散布半径 %.0fcm"),
            Strongholds.Num(), Built.Anchor.X, Built.Anchor.Y, Built.Anchor.Z, GRuinsStrongholdClusterRadius,
            Built.SourceContainerCount, Built.SourceDoorCount, Built.Chests.Num(), Built.ChestGold,
            Built.GoldPiles.Num(), Built.PileGold, Built.ChestGold + Built.PileGold, Built.Guards.Num(),
            Built.Loop.Num(), Built.LoopLength, Built.bLoopClosed ? TEXT("闭环") : TEXT("往返"),
            GRuinsStrongholdLootRadius);
    }
    UE_LOG(LogTemp, Display, TEXT("[Stronghold] 初始化完成：据点 %d 个 / 目标 %d 个；候选簇用完或不可用；本系统与边缘队分开计数"), Strongholds.Num(), Want);
    return true;
}

bool ARuinsStrongholdDirector::EnsureInitialized()
{
    if (bWorldInitialized) return true;
    UWorld* World = GetWorld();
    if (!World || World->IsNetMode(NM_Client)) return false;

    if (GRuinsStrongholdEnabled <= 0)
    {
        bWorldInitialized = true;
        UE_LOG(LogTemp, Display, TEXT("[Stronghold] Ruins.Stronghold.Enabled=0：不生成怪物据点"));
        return true;
    }

    // 与谜题共享时序：必须等谜题把 4 张箱源纸条绑到原地图容器之后，据点箱才不会被当成宿主。
    if (URuinsPuzzleSubsystem* Puzzle = World->GetSubsystem<URuinsPuzzleSubsystem>())
    {
        if (!Puzzle->IsInitialized()) return false;
    }

    const double Now = World->GetTimeSeconds();
    int32 ContainerCount = 0;
    for (TActorIterator<AExtractionChest> It(World); It; ++It)
    {
        if (IsUsableContainer(*It)) ++ContainerCount;
    }
    if (ContainerCount == 0)
    {
        if (WaitStart < 0.0) WaitStart = Now;
        if (Now - WaitStart < StrongholdInitWaitSeconds)
        {
            return false;
        }
        UE_LOG(LogTemp, Warning, TEXT("[Stronghold] 等待 %.0f 秒仍无地图容器，本局不生成据点"), StrongholdInitWaitSeconds);
        bWorldInitialized = true;
        return true;
    }

    bWorldInitialized = true;
    LogConfigOnce();
    BuildStrongholds();
    return true;
}

void ARuinsStrongholdDirector::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* World = GetWorld();
    if (!World) return;

    if (!bWorldInitialized)
    {
        InitCheckTimer -= DeltaSeconds;
        if (InitCheckTimer <= 0.f)
        {
            InitCheckTimer = 1.f;
            EnsureInitialized();
        }
        return;
    }
    if (Strongholds.Num() == 0) return;

    // 2026-12-30：守卫按只累计（到点才动）+ 每帧限量错峰推进，见 TickGuards；审计内部自带 AuditInterval。
    TickGuards(DeltaSeconds);
    LogPatrol(static_cast<float>(World->GetTimeSeconds()));
    AuditStrongholds();
}
