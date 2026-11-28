#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

class ARuinsPatrolGuard;

UCLASS(Config=Game, meta=(DisplayName="遗迹探索模式"))
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
private:
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="地表巡逻怪物类")) TSubclassOf<ARuinsPatrolGuard> SurfaceGuard;
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="地下巡逻怪物类")) TSubclassOf<ARuinsPatrolGuard> UndergroundGuard;
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="日轮圣卫类")) TSubclassOf<ARuinsPatrolGuard> SentinelClass;
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="深庭典狱长类")) TSubclassOf<ARuinsPatrolGuard> WardenClass;
    UPROPERTY(EditDefaultsOnly, Category="首领", meta=(DisplayName="无冕之王类")) TSubclassOf<ARuinsPatrolGuard> KingClass;
    UPROPERTY(EditDefaultsOnly,Config, Category="首领",meta=(DisplayName="日轮圣卫刷新概率", ClampMin="0",ClampMax="1")) float SentinelChance=.65f;
    UPROPERTY(EditDefaultsOnly,Config, Category="首领",meta=(DisplayName="深庭典狱长刷新概率", ClampMin="0",ClampMax="1")) float WardenChance=.65f;
    bool bRolledBosses=false, bSpawnSentinel=false, bSpawnWarden=false;
    bool bSunLit=false, bVaultLit=false;
    friend class FRuinsRitualTest;
    void UpdateBossRoom(ULevel* Level,bool Dungeon);
    float ExtractionResultSeconds = 0.f;
    bool bReturningToCamp = false;
    float PatrolLevelCheck = 0.f;
    int32 NextPatrolLevel = 0;
public:
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="伏击路线")) TArray<FName> AmbushRoutes = {TEXT("D05"), TEXT("U06")};
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="每个子关卡的怪物上限", ClampMin="0")) int32 MaxEnemiesPerLevel = 16;
    UPROPERTY(EditDefaultsOnly, Category="巡逻", meta=(DisplayName="每秒刷新数量上限", ClampMin="1",ClampMax="8")) int32 SpawnBudgetPerSecond = 2;
    bool IsAltarLit(bool Dungeon)const {return Dungeon?bVaultLit:bSunLit;}
    void LightAltar(bool Dungeon){(Dungeon?bVaultLit:bSunLit)=true;}
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};

