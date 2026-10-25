// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Game/CsGameModeBase.h"
#include "Player/CsPlayerState.h"
#include "CsGameModeBase_BP.generated.h"

class ACsPlayerController;


UENUM(BlueprintType)
enum class ERoundPhase : uint8
{
	Preparing,   
	InProgress,  
	RoundEnd     
};


UCLASS()
class CS2_API ACsGameModeBase_BP : public ACsGameModeBase
{
	GENERATED_BODY()

public:
	ACsGameModeBase_BP();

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
