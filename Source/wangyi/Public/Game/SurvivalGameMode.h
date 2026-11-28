#pragma once
#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "SurvivalGameMode.generated.h"

class ACombatCharacter;
class AEnemyCharacter;
UENUM(BlueprintType, meta=(DisplayName="撤离结果"))
enum class EExtractionResult : uint8 { Waiting UMETA(DisplayName="等待开始"), Playing UMETA(DisplayName="探索中"), Extracted UMETA(DisplayName="已撤离"), Dead UMETA(DisplayName="已死亡"), TimedOut UMETA(DisplayName="已超时") };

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
 UFUNCTION(BlueprintPure, Category="撤离", meta=(DisplayName="获取本局玩家")) ACombatCharacter* GetRunPlayer() const { return RunPlayer.Get(); }
 void AdvanceRun(float DeltaSeconds);
 void FinishRun(EExtractionResult Outcome);
private:
 TWeakObjectPtr<ACombatCharacter> RunPlayer;
 float SpawnCountdown=0.f;
 bool bSpeedPurchased=false;
 bool bHealthPurchased=false;
 void SpawnWave();
};
