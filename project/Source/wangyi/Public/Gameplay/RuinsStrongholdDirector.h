// 系统：玩法 / 职责：怪物据点——在建筑区（容器密集簇）一次性生成箱子/金币/守卫；守卫用调度器直驱+白名单碰撞在据点环内巡逻，发现玩家各自交回 BT 战斗 / 信号：无 / 方法：EnsureInitialized, Tick, RankContainerClusters, BuildLoopPoints, ComposeGuardRoster, DistributeGuardPhases / 依赖：AExtractionChest, AExtractionGold, AEnemyCharacter, ARuinsSquadDirector, URuinsPuzzleSubsystem
// 挂载场景：ARuinsMapGameMode 在子关卡可见后生成一个；由 Tick 自驱动（不占边缘队 4 队名额、不改边缘队逻辑）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "RuinsStrongholdDirector.generated.h"

class AExtractionChest;
class AExtractionGold;
class AEnemyCharacter;
class ULevel;

/** 一个建筑区候选：以某个地图容器为圆心，6m 内的容器数（同层 ±300cm）。 */
struct FRuinsStrongholdCluster
{
    FVector Center = FVector::ZeroVector;
    int32 ContainerCount = 0;
};

UCLASS(meta=(DisplayName="怪物据点导演"))
class WANGYI_API ARuinsStrongholdDirector : public AActor
{
    GENERATED_BODY()
public:
    ARuinsStrongholdDirector();

    virtual void Tick(float DeltaSeconds) override;

    /** 幂等：等谜题初始化完成后，按容器密集簇生成据点（一次性，一局固定，不重生）。 */
    bool EnsureInitialized();
    bool IsInitialized() const { return bWorldInitialized; }
    int32 GetStrongholdCount() const { return Strongholds.Num(); }

    // ==== 纯逻辑（可脱离世界单测，见 Wangyi.Stronghold.Plan）====
    static constexpr int32 DefaultStrongholdCount = 3;
    static constexpr int32 DefaultChestCount = 5;
    static constexpr int32 DefaultGoldPileCount = 6;
    static constexpr int32 DefaultGuardCount = 5;
    static constexpr float DefaultClusterRadius = 2000.f;
    static constexpr int32 DefaultMinContainers = 2;
    static constexpr float DefaultMinSeparation = 2500.f;
    static constexpr float DefaultPatrolRadius = 1200.f;
    /** 容器密集簇候选：按 6m 内同层容器数从多到少排序，并去掉彼此过近的重复簇。 */
    static void RankContainerClusters(const TArray<FVector>& Containers, float Radius, int32 MinCount,
        float MaxZDiff, TArray<FRuinsStrongholdCluster>& Out);
    /** 以 Center 为圆心生成 PointCount 个巡逻环点（XY；Z 先用 Center.Z，世界侧再贴地）。 */
    static void BuildLoopPoints(const FVector& Center, float Radius, int32 PointCount, float StartAngleRad,
        TArray<FVector>& Out);
    /** 守卫编制：只出 Basic/Scout，Count>=2 时两种都在场。 */
    static void ComposeGuardRoster(int32 Count, FRandomStream& Stream, TArray<TSubclassOf<AEnemyCharacter>>& Out);
    /** 守卫相位：按环长均匀铺开并交替方向（避免同向叠在一起）。 */
    static void DistributeGuardPhases(float LoopLength, int32 GuardCount, FRandomStream& Stream,
        TArray<float>& OutDistances, TArray<int32>& OutDirections);
    /** 据点箱子的丰厚池：Armory / Altar / TradeCache / ChapelReliquary。 */
    static TArray<FName> LootPools();
    /** 金币总数（箱子 GoldReward + 金币堆 Amount）。 */
    static int32 SumGold(const TArray<int32>& Amounts);

private:
    struct FGuardState
    {
        TWeakObjectPtr<AEnemyCharacter> Actor;
        float Distance = 0.f;
        float Speed = 220.f;
        int32 Direction = 1;
        float PreferredAngle = 0.f;
        float StallSeconds = 0.f;
        float TravelledCm = 0.f;
        float PendingStep = 0.f;   // 分帧错峰：这只守卫累计到自己的间隔才推进
        bool bWasCombat = false;
        int32 DirectBlockedCount = 0;
        int32 AllBlockedCount = 0;
    };
    struct FStronghold
    {
        FVector Anchor = FVector::ZeroVector;
        float Radius = 900.f;
        TWeakObjectPtr<ULevel> Level;
        int32 SourceContainerCount = 0;
        int32 SourceDoorCount = 0;
        TArray<TWeakObjectPtr<AExtractionChest>> Chests;
        TArray<TWeakObjectPtr<AExtractionGold>> GoldPiles;
        TArray<FVector> Loop;
        bool bLoopClosed = true;
        float LoopLength = 0.f;
        TArray<FGuardState> Guards;
        int32 GuardCursor = 0;   // 分帧错峰的轮转起点
        int32 ChestGold = 0;
        int32 PileGold = 0;
        double LastPatrolLogTime = -1000.0;
        double LastAuditTime = -1000.0;
        int32 PenetrationCount = 0;
        int32 TunnelCount = 0;
        int32 OutOfZoneCount = 0;
        TMap<TWeakObjectPtr<AEnemyCharacter>, FVector> AuditLast;
    };

    TArray<FStronghold> Strongholds;
    bool bWorldInitialized = false;
    bool bConfigLogged = false;
    double WaitStart = -1.0;
    float InitCheckTimer = 0.f;
    // 同类怪忽略名单缓存（AEnemyCharacter 注册表版本号变化才重建，避免每拍 TActorIterator 全场景）
    TArray<AActor*> CachedIgnoredEnemies;
    uint64 CachedIgnoredEnemiesVersion = MAX_uint64;
    double LastStrongholdAuditTime = -1000.0;
    const TArray<AActor*>& GetIgnoredEnemies(UWorld* World);

    void LogConfigOnce();
    bool BuildStrongholds();
    bool TryPickAnchor(UWorld* World, const TArray<FVector>& ExistingAnchors, const TArray<FVector>& Exclusions,
        const FVector& CandidateCenter, float CandidateZ, FVector& OutAnchor);
    bool SpawnChest(UWorld* World, FStronghold& Stronghold, const FVector& Anchor, TArray<FVector>& Occupied,
        const TArray<AActor*>& IgnoredEnemies, float MaxRadius, int32 Index, const TArray<FVector>& AvoidPath);
    bool SpawnGoldPile(UWorld* World, ULevel* Level, FStronghold& Stronghold, const FVector& Anchor,
        TArray<FVector>& Occupied, const TArray<AActor*>& IgnoredEnemies, float MaxRadius, int32 Index, int32 Amount,
        const TArray<FVector>& AvoidPath);
    bool BuildPatrolLoop(UWorld* World, FStronghold& Stronghold, const TArray<AActor*>& IgnoredEnemies);
    void SpawnGuards(UWorld* World, ULevel* Level, FStronghold& Stronghold, FRandomStream& Stream,
        TArray<AActor*>& IgnoredEnemies);
    void TickGuards(float StepSeconds);
    void AuditStrongholds();
    void LogPatrol(float NowSeconds);
};
