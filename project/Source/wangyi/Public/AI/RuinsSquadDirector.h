// 系统：刷怪 / 职责：遗迹巡逻编队调度器——维持地表/地下的巡逻总量上限（死亡或离场后补刷），并让"横穿队伍"沿开放路线走到终点后离场（过程中发现过玩家的队伍不离场）/ 信号：无 / 方法：RegisterLevel, Tick, CountAlive, TrySpawnOne / 依赖：FRuinsSquadBuilder, AEnemyCharacter, ARuinsPatrolPoint, ULevel
// 挂载场景：由 ARuinsMapGameMode 在子关卡可见后创建/登记；每个 GameMode 一个
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RuinsSquadDirector.generated.h"

class AEnemyCharacter;
class ARuinsPatrolPoint;
class ULevel;

UCLASS()
class WANGYI_API ARuinsSquadDirector : public AActor
{
    GENERATED_BODY()

public:
    ARuinsSquadDirector();

    /** 一支在编的巡逻队 */
    struct FSquad
    {
        TArray<TWeakObjectPtr<AEnemyCharacter>> Members;
        TArray<ARuinsPatrolPoint*> Points;
        FName RouteName;
        bool bDungeon = false;
        // 开放路线（首点=地图边缘入口、末点=出口）→ 走到终点可以"离场"
        bool bTransit = false;
        // 当前是否处于战斗（每帧刷新，**不是粘性标记**）：
        // 脱战后队伍会自己回到路线继续巡逻，走到终点照常离场（需求方 2026-12-02 口径）。
        bool bInCombat = false;
    };

    /** 由 GameMode 在子关卡可见后调用：登记该层的路线，并立刻按上限刷满 */
    void RegisterLevel(ULevel* Level, bool bDungeon);

    /** 把当前编队状态打到日志（控制台命令 Ruins.SquadStatus 用；也可在蓝图里调） */
    void DumpStatus() const;

    virtual void Tick(float DeltaSeconds) override;

    // 补刷检查间隔（秒）
    UPROPERTY(EditAnywhere, Category = "Squad")
    float RefreshInterval = 1.5f;

    // 到达"终点"的判定半径：横穿队伍走到离末点这么近就算出图
    UPROPERTY(EditAnywhere, Category = "Squad")
    float ExitRadius = 400.f;

    // 同时在场上限
    UPROPERTY(EditAnywhere, Category = "Squad")
    int32 SurfaceCap = 30;

    UPROPERTY(EditAnywhere, Category = "Squad")
    int32 DungeonCap = 12;

private:
    /** 一个子关卡里的路线集合 */
    struct FLevelRoutes
    {
        TWeakObjectPtr<ULevel> Level;
        bool bDungeon = false;
        TArray<FName> RouteNames;                            // 已排序，保证结果可复现
        TMap<FName, TArray<ARuinsPatrolPoint*>> Routes;       // 已按 Order 排序
    };

    TArray<FLevelRoutes> Levels;
    TArray<FSquad> Squads;
    float RefreshTimer = 0.f;

    // 该层当前**存活**的巡逻怪数量（死亡/离场后自动不算）
    int32 CountAlive(bool bDungeon) const;

    // 挑一条"没被在编队伍占用"的路线刷一队；优先开放路线（保证有横穿发生）
    bool TrySpawnOne(bool bDungeon);

    // 横穿队伍到终点：未发现玩家就整队销毁（离场）。返回离场队伍数
    int32 TickExitDespawn();
};
