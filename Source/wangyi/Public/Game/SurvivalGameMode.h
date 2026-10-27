// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TargetPoint.h"
#include "Game/MatchGameMode.h"
#include "SurvivalGameMode.generated.h"

class AEnemyCharacter;
class AMatchPlayerController;
class AEnemyAIController;
class UBehaviorTree;

/**
 * 
 */
UCLASS()
class WANGYI_API ASurvivalGameMode : public AMatchGameMode
{
	GENERATED_BODY()
	
public:
	ASurvivalGameMode();

	virtual void HandleDeath(AController* DeadController, AController* AttackController) override;
	
protected:

	UPROPERTY(EditDefaultsOnly, Category = "Respawn")
	float RespawnDelay = 3.0f;
	
	void RespawnPlayer(AController* Controller);
	
	
	
	FTimerHandle WinTimerHandle;
	
	UPROPERTY(EditAnywhere)
	int Killmit = 5;
	
	int GameTime = 300;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	TArray<ATargetPoint*> AIPoints;
	
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TSubclassOf<AEnemyCharacter> AIPawnClass;
	
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TSubclassOf<AEnemyAIController> AIControllerClass;

	void RespawnAI();
	void HandleWin(AMatchPlayerController* PlayerController);
	virtual void BeginPlay() override;
};

