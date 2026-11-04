// 系统：游戏 / 职责：团队竞技GameMode，回合阶段管理、分配队伍、回合开始结束 / 信号：无 / 方法：BeginPlay, OnPostLogin, AssignTeam, RestartPlayer, HandleDeath, RefreshRoundState, StartRound, EndRound, RoundTimeUp, CheckRoundEnd / 依赖：AMatchGameMode, AMatchPlayerController, AMatchPlayerState
// 挂载场景：团队竞技地图（本Demo暂不参与默认模式）
#pragma once

#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "Player/MatchPlayerState.h"
#include "TeamMatchGameMode.generated.h"

class AMatchPlayerController;

UENUM(BlueprintType)
enum class ERoundPhase : uint8
{
	Preparing,
	InProgress,
	RoundEnd
};

UCLASS()
class WANGYI_API ATeamMatchGameMode : public AMatchGameMode
{
	GENERATED_BODY()

public:
	ATeamMatchGameMode();

	virtual void BeginPlay() override;
	
	virtual void OnPostLogin(AController* NewPlayer) override;
	
	void AssignTeam(AController* Controller);
    virtual void RestartPlayer(AController* NewPlayer) override;
	
	virtual void HandleDeath(AController* DeadController, AController* AttackController) override;

protected:

	UPROPERTY(EditDefaultsOnly, Category = "Round")
	ERoundPhase RoundPhase = ERoundPhase::Preparing;

	UPROPERTY(EditDefaultsOnly, Category = "Round")
	int32 CurrentRound = 0;
	
	UPROPERTY(EditDefaultsOnly, Category = "Round")
	float RoundTime = 120.0f;

	FTimerHandle RoundTimerHandle;
	
	UPROPERTY(EditDefaultsOnly, Category = "Economy")
	int32 RoundStartMoney = 800;

	
	void RefreshRoundState();
    void StartRound();
	void EndRound(ETeam Winner);
	void RoundTimeUp();
	void CheckRoundEnd();
};
