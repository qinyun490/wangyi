// 系统：游戏 / 职责：单人搜打撤规则，对局状态机、胜负判定、刷怪/撤离/迷雾调度 / 信号：OnUpdated / 方法：StartRun, AddGold, BuyUpgrade, RestartRun, IsRunning, GetRunPlayer, AdvanceRun, FinishRun, SpawnWave / 依赖：AMatchGameMode, ACombatCharacter, AEnemyCharacter
// 挂载场景：主地图的GameMode Override
#pragma once
#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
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
 virtual void Tick(float DeltaSeconds) override;
 virtual void HandleDeath(AController* DeadController, AController* AttackController) override;
 virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Extraction") float RoundDuration=360.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Extraction") float ExitOpenTime=120.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Extraction") float ExtractionDuration=8.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Extraction") int32 GoldLimit=999;
 UPROPERTY(EditAnywhere, Category="Tide") TSubclassOf<AEnemyCharacter> AIPawnClass;
 UPROPERTY(EditAnywhere, Category="Tide") int32 MaxAliveEnemies=12;
 UPROPERTY(EditAnywhere, Category="Tide") float SpawnInterval=15.f;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") EExtractionResult Result=EExtractionResult::Waiting;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") float Elapsed=0.f;
 UPROPERTY(BlueprintReadOnly, Category="Extraction") float Remaining=360.f;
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
 void AdvanceRun(float DeltaSeconds);
 void FinishRun(EExtractionResult Outcome);
private:
 TWeakObjectPtr<ACombatCharacter> RunPlayer;
 float SpawnCountdown=0.f;
 bool bSpeedPurchased=false;
 bool bHealthPurchased=false;
 void SpawnWave();
};
