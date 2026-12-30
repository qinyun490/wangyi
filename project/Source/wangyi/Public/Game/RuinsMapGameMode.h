// 系统：游戏 / 职责：秘境地图专用GameMode，继承SurvivalGameMode，覆盖Tick与重启逻辑；Tick 里另有一件事：子关卡（L_Surface/L_Underground）加载后按巡逻路点批量刷出带模型的守卫 / 信号：无 / 方法：Tick, PlayerCanRestart_Implementation / 依赖：ASurvivalGameMode, ARuinsPatrolGuard
// 挂载场景：秘境地图
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

class ACombatCharacter;
class AEnemyCharacter;
class ARuinsPatrolGuard;

UCLASS(Config=Game, meta=(DisplayName="遗迹探索模式"))
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

    // ==== 出生预加载（自 main 并入）====
    // 先等地面流送就绪，再生成角色，避免出生瞬间踩空到未加载的地形里。
    virtual void RestartPlayer(AController* NewPlayer) override;
    /** 出生区域预加载半径；1 表示包含对角线邻居的 3×3，联机与单机共用。 */
    UPROPERTY(Config, EditDefaultsOnly, Category="出生", meta=(DisplayName="出生预加载半径", ClampMin="0", ClampMax="3"))
    int32 SpawnPreloadRadius = 1;
private:
    // 等待中的本地出生请求：流送就绪那一帧再补上
    TWeakObjectPtr<AController> PendingLocalSpawn;
    void SpawnLocalPlayerWhenReady();
    // 已经刷过守卫的子关卡，避免同一层反复 Populate
    TSet<TWeakObjectPtr<ULevel>> PopulatedPatrolLevels;
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="地表巡逻怪物类")) TSubclassOf<ARuinsPatrolGuard> SurfaceGuard;
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="地下巡逻怪物类")) TSubclassOf<ARuinsPatrolGuard> UndergroundGuard;
    // 巡逻编队调度器（2026-12-02）：维持地表/地下总量上限（死亡补刷）+ 横穿队伍到终点离场
    UPROPERTY() TObjectPtr<class ARuinsSquadDirector> SquadDirector;
    // 怪物据点导演（2026-12-30）：容器密集簇选建筑区，一次性生成箱子/金币/守卫（与边缘队独立计数）
    UPROPERTY() TObjectPtr<class ARuinsStrongholdDirector> StrongholdDirector;

    // ==== 首领刷新与祭坛（自 main 并入）====
    // 由 Config 读（DefaultGame.ini 的 [/Script/wangyi.RuinsMapGameMode] 已配好两条概率）
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="日轮圣卫类")) TSubclassOf<ARuinsPatrolGuard> SentinelClass;
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="深庭典狱长类")) TSubclassOf<ARuinsPatrolGuard> WardenClass;
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="无冕之王类")) TSubclassOf<ARuinsPatrolGuard> KingClass;
    UPROPERTY(EditDefaultsOnly,Config, Category="首领",meta=(DisplayName="日轮圣卫刷新概率", ClampMin="0",ClampMax="1")) float SentinelChance=.65f;
    UPROPERTY(EditDefaultsOnly,Config, Category="首领",meta=(DisplayName="深庭典狱长刷新概率", ClampMin="0",ClampMax="1")) float WardenChance=.65f;
    bool bRolledBosses=false, bSpawnSentinel=false, bSpawnWarden=false;
    bool bSunLit=false, bVaultLit=false;
    friend class FRuinsRitualTest;
    void UpdateBossRoom(ULevel* Level,bool Dungeon);

    int32 NextPatrolLevel = 0;
    float ExtractionResultSeconds = 0.f;
    bool bReturningToCamp = false;
    float PatrolLevelCheck = 0.f;
public:
    // 巡逻刷新参数（自 main 并入）：伏击路线名、每个子关卡上限、每秒刷新预算
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="伏击路线")) TArray<FName> AmbushRoutes = {TEXT("D05"), TEXT("U06")};
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="每个子关卡的怪物上限", ClampMin="0")) int32 MaxEnemiesPerLevel = 16;
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="每秒刷新数量上限", ClampMin="1",ClampMax="8")) int32 SpawnBudgetPerSecond = 2;
    bool IsAltarLit(bool Dungeon)const {return Dungeon?bVaultLit:bSunLit;}
    void LightAltar(bool Dungeon){(Dungeon?bVaultLit:bSunLit)=true;}
};
