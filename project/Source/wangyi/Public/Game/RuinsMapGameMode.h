// 系统：游戏 / 职责：秘境地图专用GameMode，继承SurvivalGameMode，覆盖Tick与重启逻辑；Tick 里另有一件事：子关卡（L_Surface/L_Underground）加载后按巡逻路点批量刷出带模型的守卫 / 信号：无 / 方法：Tick, PlayerCanRestart_Implementation / 依赖：ASurvivalGameMode, ARuinsPatrolGuard
// 挂载场景：秘境地图
#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

class ARuinsPatrolGuard;

UCLASS()
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
private:
    // 已经刷过守卫的子关卡，避免同一层反复 Populate
    TSet<TWeakObjectPtr<ULevel>> PopulatedPatrolLevels;
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> SurfaceGuard;
    UPROPERTY(EditDefaultsOnly, Category="Patrol") TSubclassOf<ARuinsPatrolGuard> UndergroundGuard;
    // 巡逻编队调度器（2026-12-02）：维持地表/地下总量上限（死亡补刷）+ 横穿队伍到终点离场
    UPROPERTY() TObjectPtr<class ARuinsSquadDirector> SquadDirector;
    float ExtractionResultSeconds = 0.f;
    bool bReturningToCamp = false;
    float PatrolLevelCheck = 0.f;
};

