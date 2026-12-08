#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RuinsMapGameMode.generated.h"

UCLASS(meta=(DisplayName="对局模式"))
class WANGYI_API AMatchGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
    AMatchGameMode();
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

	virtual void HandleDeath(AController* DeadController, AController* AttackController);
};

class ACombatCharacter;
class AEnemyCharacter;
UENUM(BlueprintType, meta=(DisplayName="撤离结果"))
enum class EExtractionResult : uint8 { Waiting UMETA(DisplayName="等待开始"), Playing UMETA(DisplayName="探索中"), Extracted UMETA(DisplayName="已撤离"), Dead UMETA(DisplayName="已死亡"), TimedOut UMETA(DisplayName="已超时"), Settling UMETA(DisplayName="正在保存结果") };

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FExtractionUpdated);

// 单人撤离规则，界面通过游戏模式读取本局状态。
UCLASS(meta=(DisplayName="生存撤离模式"))
class WANGYI_API ASurvivalGameMode : public AMatchGameMode
{
 GENERATED_BODY()
public:
 ASurvivalGameMode();
 virtual void Tick(float DeltaSeconds) override;
 virtual void HandleDeath(AController* DeadController, AController* AttackController) override;
 virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="撤离", meta=(DisplayName="单局时长")) float RoundDuration=360.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="撤离", meta=(DisplayName="撤离点开放时间")) float ExitOpenTime=120.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="撤离", meta=(DisplayName="撤离读条时长")) float ExtractionDuration=8.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="撤离", meta=(DisplayName="金币上限")) int32 GoldLimit=999;
 UPROPERTY(EditAnywhere, Category="潮汐", meta=(DisplayName="敌人角色类")) TSubclassOf<AEnemyCharacter> AIPawnClass;
 UPROPERTY(EditAnywhere, Category="潮汐", meta=(DisplayName="存活敌人上限")) int32 MaxAliveEnemies=12;
 UPROPERTY(EditAnywhere, Category="潮汐", meta=(DisplayName="刷新间隔")) float SpawnInterval=15.f;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="本局结果")) EExtractionResult Result=EExtractionResult::Waiting;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="已用时间")) float Elapsed=0.f;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="剩余时间")) float Remaining=360.f;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="撤离进度")) float ExitProgress=0.f;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="撤离点已开放")) bool bExitOpen=false;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="金币")) int32 Gold=0;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="击败数")) int32 Kills=0;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="携带物品价值")) int32 CarriedValue=0;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="撤出物品价值")) int32 ExtractedValue=0;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="得分")) int32 Score=0;
 UPROPERTY(BlueprintReadOnly, Category="撤离", meta=(DisplayName="潮汐阶段")) int32 TideStage=0;
 UPROPERTY(BlueprintAssignable, Category="撤离", meta=(DisplayName="对局状态更新时")) FExtractionUpdated OnUpdated;
 UFUNCTION(BlueprintCallable, Category="撤离", meta=(DisplayName="开始探索")) bool StartRun(UPARAM(DisplayName="玩家") ACombatCharacter* Player);
 UFUNCTION(BlueprintCallable, Category="撤离", meta=(DisplayName="增加金币")) bool AddGold(UPARAM(DisplayName="数量") int32 Amount);
 UFUNCTION(BlueprintCallable, Category="撤离", meta=(DisplayName="购买升级")) bool BuyUpgrade(UPARAM(DisplayName="升级速度") bool bSpeedUpgrade);
 UFUNCTION(BlueprintCallable, Category="撤离", meta=(DisplayName="重新开始探索")) void RestartRun();
 UFUNCTION(BlueprintPure, Category="撤离", meta=(DisplayName="探索进行中")) bool IsRunning() const { return Result==EExtractionResult::Playing; }
 UFUNCTION(BlueprintPure, Category="撤离", meta=(DisplayName="获取本局玩家")) virtual ACombatCharacter* GetRunPlayer() const { return RunPlayer.Get(); }
 virtual ACombatCharacter* FindRaidTarget(FVector Origin) const { return GetRunPlayer(); }
 virtual bool IsActiveRaidPlayer(const ACombatCharacter* Player) const { return Player && Player == GetRunPlayer(); }
 virtual void AdvanceRun(float DeltaSeconds);
 void FinishRun(EExtractionResult Outcome);
private:
 TWeakObjectPtr<ACombatCharacter> RunPlayer;
 float SpawnCountdown=0.f;
 bool bSpeedPurchased=false;
 bool bHealthPurchased=false;
 void SpawnWave();
};

class ARuinsPatrolGuard;

UCLASS(Config=Game, meta=(DisplayName="遗迹探索模式"))
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
    virtual void RestartPlayer(AController* NewPlayer) override;
    /** 出生区域预加载半径；1 表示包含对角线邻居的 3×3，联机与单机共用。 */
    UPROPERTY(Config, EditDefaultsOnly, Category="出生", meta=(DisplayName="出生预加载半径", ClampMin="0", ClampMax="3"))
    int32 SpawnPreloadRadius = 1;
private:
    TWeakObjectPtr<AController> PendingLocalSpawn;
    void SpawnLocalPlayerWhenReady();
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
