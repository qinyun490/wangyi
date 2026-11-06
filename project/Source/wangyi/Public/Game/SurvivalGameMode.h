// 系统：游戏 / 职责：单人搜打撤规则，对局状态机、胜负判定、刷怪/撤离/迷雾调度 / 信号：OnUpdated / 方法：StartRun, AddGold, BuyUpgrade, RestartRun, IsRunning, GetRunPlayer, AdvanceRun, FinishRun, SpawnWave / 依赖：AMatchGameMode, ACombatCharacter, AEnemyCharacter, UMJGameConfigData
// 挂载场景：主地图的GameMode Override
#pragma once
#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "Systems/MJGameConfigData.h"
#include "SurvivalGameMode.generated.h"

class ACombatCharacter;
class AEnemyCharacter;
UENUM(BlueprintType)
enum class EExtractionResult : uint8 { Waiting, Playing, Extracted, Dead, TimedOut };

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FExtractionUpdated);

// Single-player extraction rules. UI reads this object through GetGameMode.
UCLASS()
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

 // ==== 演示 / 自测：一条控制台命令把 5 种怪连武器一起刷到玩家面前 ====
 // 用法：PIE 里按 ~ 打开控制台，输入 MJDemoShowcase
 // 目的：不用建任何蓝图、不用在关卡里摆任何东西，就能看全 5 种怪的机制。
 // 它会在运行时造武器数据（不入库），所以不依赖编辑器里手工建的资产。
 UFUNCTION(Exec, BlueprintCallable, Category="Demo")
 void MJDemoShowcase();

 // ==== 模型对位：在 PIE 控制台里现场调主角/武器的相对变换 ====
 // 用法：MJMeshTune Z=-88 Yaw=-90          只调主角
 //       MJMeshTune WZ=-20 WYaw=0 WScale=0.5   只调武器
 //       MJMeshTune                        不带参数=只打印当前值
 // 为什么做成命令：轴心偏移和朝向是模型自己的属性，只能看着调，
 // 写成控制台命令就不用每试一组数字就重编译一次。
 UFUNCTION(Exec, BlueprintCallable, Category="Demo")
 void MJMeshTune();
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
 int32 GetMaxAliveEnemies() const { return ConfigData ? ConfigData->MaxAliveEnemies : 12; }
 float GetSpawnInterval() const { return ConfigData ? ConfigData->SpawnInterval : 15.f; }
 void SpawnWave();
 // 地图里有巡逻路线但没放刷队器时，自动补一个（bEnsurePatrolSquadSpawner 控制）
 void EnsurePatrolSquadSpawner();
};