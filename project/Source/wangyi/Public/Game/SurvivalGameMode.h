// 系统：游戏 / 职责：单人搜打撤规则，对局状态机、胜负判定、刷怪/撤离/迷雾调度 / 信号：OnUpdated / 方法：StartRun, AddGold, BuyUpgrade, RestartRun, IsRunning, GetRunPlayer, AdvanceRun, FinishRun, SpawnWave / 依赖：AMatchGameMode, ACombatCharacter, AEnemyCharacter, UMJGameConfigData
// 挂载场景：主地图的GameMode Override
#pragma once
#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "Systems/MJGameConfigData.h"
#include "SurvivalGameMode.generated.h"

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
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void HandleDeath(AController* DeadController, AController* AttackController) override;
 virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Config")
 TSoftObjectPtr<UMJGameConfigData> GameConfigData;
 UPROPERTY(EditAnywhere, Category="Tide") TSubclassOf<AEnemyCharacter> AIPawnClass;
 // 分阶段刷怪的"类型池"：非空时优先于 AIPawnClass，每次刷怪随机取一型
 // （5 种怪物类型就是这么都能上场的：光靠一个 AIPawnClass 永远只出一种）
 UPROPERTY(EditAnywhere, Category="Tide") TArray<TSubclassOf<AEnemyCharacter>> AIPawnClasses;
 // 存活上限/刷新间隔的「属性默认值」（自 main 并入）：没配 ConfigData 的地图用它，配了就以配置为准。
 UPROPERTY(EditAnywhere, Category="潮汐", meta=(DisplayName="存活敌人上限")) int32 MaxAliveEnemies=12;
 UPROPERTY(EditAnywhere, Category="潮汐", meta=(DisplayName="刷新间隔")) float SpawnInterval=15.f;
 // 是否由本模式自己按 SpawnInterval 刷波（默认开：单人/团队模式靠它维持压力）。
 // 秘境图由编队调度器 ARuinsSquadDirector 统一负责，ARuinsMapGameMode 构造里会关掉——
 // 两套刷怪同时往同一片区域塞人，队形必然互相卡位（需求方 2026-12-02 反馈）。
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spawn", meta=(DisplayName="启用波次刷怪"))
 bool bEnableWaveSpawning = true;
 // 地图里摆了 AMJPatrolRoute 但没放 AMJPatrolSquadSpawner 时，自动补一个刷队器
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Squad") bool bEnsurePatrolSquadSpawner=true;
 // 自动补出来的刷队器用这个类（想换子类就填）
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Squad") TSubclassOf<class AMJPatrolSquadSpawner> PatrolSpawnerClass;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") EExtractionResult Result=EExtractionResult::Waiting;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") float Elapsed=0.f;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") float Remaining=0.f;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") float ExitProgress=0.f;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") bool bExitOpen=false;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 Gold=0;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 Kills=0;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 CarriedValue=0;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 ExtractedValue=0;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 Score=0;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") int32 TideStage=0;
 UPROPERTY(BlueprintAssignable, Category="Extraction") FExtractionUpdated OnUpdated;
 UFUNCTION(BlueprintCallable, Category="Extraction") bool StartRun(ACombatCharacter* Player);
 UFUNCTION(BlueprintCallable, Category="Extraction") bool AddGold(int32 Amount);
 UFUNCTION(BlueprintCallable, Category="Extraction") bool BuyUpgrade(bool bSpeedUpgrade);
 UFUNCTION(BlueprintCallable, Category="Extraction") void RestartRun();
 UFUNCTION(BlueprintPure, Category="Extraction") bool IsRunning() const { return Result==EExtractionResult::Playing; }
 UFUNCTION(BlueprintPure, Category="Extraction") ACombatCharacter* GetRunPlayer() const { return RunPlayer.Get(); }
 UFUNCTION(BlueprintCallable, Category="Config") UMJGameConfigData* GetConfigData() const;

 // ==== 本次目标（自 main 并入的判定钩子）====
 // main 的守卫/交互代码用这两个接口问"这个玩家还算不算本局有效目标"，
 // 单人模式下等价于"是不是当前跑图玩家"；联机时子类可放开为任意存活参战者。
 UFUNCTION(BlueprintPure, Category="Extraction") virtual bool IsActiveRaidPlayer(const ACombatCharacter* Player) const { return Player && Player == GetRunPlayer(); }
 virtual ACombatCharacter* FindRaidTarget(FVector Origin) const { return GetRunPlayer(); }

 // ==== 演示 / 自测：一条控制台命令把 5 种怪连武器一起刷到玩家面前 ====
 // 用法：PIE 里按 ~ 打开控制台，输入 MJDemoShowcase
 // 目的：不用建任何蓝图、不用在关卡里摆任何东西，就能看全 5 种怪的机制。
 // 它会在运行时造武器数据（不入库），所以不依赖编辑器里手工建的资产。
 UFUNCTION(Exec, BlueprintCallable, Category="Demo")
 void MJDemoShowcase();
 UFUNCTION(BlueprintPure, Category="Config") float GetRoundDuration() const { return ConfigData ? ConfigData->RoundDuration : 360.f; }
 UFUNCTION(BlueprintPure, Category="Config") float GetExitOpenTime() const { return ConfigData ? ConfigData->ExitOpenTime : 120.f; }
 UFUNCTION(BlueprintPure, Category="Config") float GetExtractionDuration() const { return ConfigData ? ConfigData->ExtractionDuration : 8.f; }
 void AdvanceRun(float DeltaSeconds);
 void FinishRun(EExtractionResult Outcome);
private:
 TWeakObjectPtr<ACombatCharacter> RunPlayer;
 float SpawnCountdown=0.f;
 bool bSpeedPurchased=false;
 bool bHealthPurchased=false;
 mutable UMJGameConfigData* ConfigData=nullptr;
 int32 GetGoldLimit() const { return ConfigData ? ConfigData->GoldLimit : 999; }
 int32 GetMaxAliveEnemies() const { return ConfigData ? ConfigData->MaxAliveEnemies : MaxAliveEnemies; }
 float GetSpawnInterval() const { return ConfigData ? ConfigData->SpawnInterval : SpawnInterval; }
 void SpawnWave();
 // 地图里有巡逻路线但没放刷队器时，自动补一个（bEnsurePatrolSquadSpawner 控制）
 void EnsurePatrolSquadSpawner();
};
