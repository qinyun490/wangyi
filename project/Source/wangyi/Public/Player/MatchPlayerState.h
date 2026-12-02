// 系统：玩家 / 职责：玩家状态，可复制：死亡数、击杀数、队伍、金币 / 信号：无 / 方法：GetLifetimeReplicatedProps, OnRep_Death, OnRep_Kills, OnRep_Team, OnRep_Money / 依赖：APlayerState, AMatchPlayerState（ETeam）, UPlayerHUDWidget
// 挂载场景：玩家状态蓝图
#pragma once

#include "CoreMinimal.h"
#include "Game/TeamMatchGameState.h"
#include "GameFramework/PlayerState.h"
#include "MatchPlayerState.generated.h"

class UPlayerHUDWidget;

UCLASS(meta=(DisplayName="对局玩家状态"))
class WANGYI_API AMatchPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	UPROPERTY(ReplicatedUsing = OnRep_Death)
	int32 Death = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Kills)
	int32 Kills = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Team)
	ETeam Team = ETeam::None;

	UPROPERTY(ReplicatedUsing = OnRep_Money)
	int32 Money = 0;
	
	UPROPERTY()
	int32 CurrentMoney = 0;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	void OnRep_Death();

	UFUNCTION()
	void OnRep_Kills();

	UFUNCTION()
	void OnRep_Team();

	UFUNCTION()
	void OnRep_Money();

private:

	UPlayerHUDWidget* GetHUDWidget() const;
};