// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "TeamMatchGameState.generated.h"

UENUM(BlueprintType)
enum class ERoundState : uint8
{
    Warmup,
    InProgress,
    RoundEnd
};


UENUM(BlueprintType)
enum class ETeam : uint8
{
	None UMETA(DisplayName = "None"),
	T UMETA(DisplayName = "T"),
	CT UMETA(DisplayName = "CT")
};

UCLASS()
class WANGYI_API ATeamMatchGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	// 获取某队伍比分
	UFUNCTION(BlueprintPure, Category = "Team")
	int32 GetTeamScore(ETeam Team) const;

	// 获取某队伍玩家数
	UFUNCTION(BlueprintPure, Category = "Team")
	int32 GetTeamPlayerCount(ETeam Team) const;

	// 设置比分
	void SetTeamScore(ETeam Team, int32 NewScore);

	// 增加比分
	void AddTeamScore(ETeam Team, int32 Delta);

	// 当前回合数
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	int32 RoundNumber = 0;

	// 当前回合状态
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	ERoundState RoundState = ERoundState::Warmup;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> Characters;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> CT_Characters;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> T_Characters;

protected:
	// 队伍比分
	UPROPERTY(ReplicatedUsing = OnRep_TeamScores, BlueprintReadOnly, Category = "Team")
	int32 TScore = 0;

	UPROPERTY(ReplicatedUsing = OnRep_TeamScores, BlueprintReadOnly, Category = "Team")
	int32 CTScore = 0;

	UFUNCTION()
	void OnRep_TeamScores();

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};