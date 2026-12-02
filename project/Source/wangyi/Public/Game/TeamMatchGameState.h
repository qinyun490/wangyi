// 系统：游戏 / 职责：团队竞技对局状态，队伍比分、回合数、回合状态、角色列表，可复制 / 信号：无 / 方法：GetTeamScore, GetTeamPlayerCount, SetTeamScore, AddTeamScore, GetLifetimeReplicatedProps, OnRep_TeamScores / 依赖：AGameStateBase, ACombatCharacter, ETeam
// 挂载场景：团队竞技地图（本Demo暂不参与默认模式）
#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "TeamMatchGameState.generated.h"

UENUM(BlueprintType, meta=(DisplayName="回合状态"))
enum class ERoundState : uint8
{
    Warmup UMETA(DisplayName="热身"),
    InProgress UMETA(DisplayName="进行中"),
    RoundEnd UMETA(DisplayName="回合结束")
};


UENUM(BlueprintType, meta=(DisplayName="所属队伍"))
enum class ETeam : uint8
{
	None UMETA(DisplayName="无队伍"),
	T UMETA(DisplayName="进攻方"),
	CT UMETA(DisplayName="防守方")
};

UCLASS(meta=(DisplayName="团队对战状态"))
class WANGYI_API ATeamMatchGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	// 获取某队伍比分
	UFUNCTION(BlueprintPure, Category="队伍", meta=(DisplayName="获取队伍得分"))
	int32 GetTeamScore(UPARAM(DisplayName="队伍") ETeam Team) const;

	// 获取某队伍玩家数
	UFUNCTION(BlueprintPure, Category="队伍", meta=(DisplayName="获取队伍人数"))
	int32 GetTeamPlayerCount(UPARAM(DisplayName="队伍") ETeam Team) const;

	// 设置比分
	void SetTeamScore(ETeam Team, int32 NewScore);

	// 增加比分
	void AddTeamScore(ETeam Team, int32 Delta);

	// 当前回合数
	UPROPERTY(Replicated, BlueprintReadOnly, Category="对局", meta=(DisplayName="回合编号"))
	int32 RoundNumber = 0;

	// 当前回合状态
	UPROPERTY(Replicated, BlueprintReadOnly, Category="对局", meta=(DisplayName="当前回合状态"))
	ERoundState RoundState = ERoundState::Warmup;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> Characters;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> CT_Characters;
	
	UPROPERTY(Replicated)
	TArray<ACombatCharacter*> T_Characters;

protected:
	// 队伍比分
	UPROPERTY(ReplicatedUsing = OnRep_TeamScores, BlueprintReadOnly, Category="队伍", meta=(DisplayName="进攻方得分"))
	int32 TScore = 0;

	UPROPERTY(ReplicatedUsing = OnRep_TeamScores, BlueprintReadOnly, Category="队伍", meta=(DisplayName="防守方得分"))
	int32 CTScore = 0;

	UFUNCTION()
	void OnRep_TeamScores();

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};