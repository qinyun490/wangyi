// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TargetPoint.h"
#include "Game/CsGameModeBase.h"
#include "CsGameModeBase_SD.generated.h"

class ACsAICharacter;
class ACsPlayerController;
class ACsAIController;
class UBehaviorTree;

/**
 * 
 */
UCLASS()
class CS2_API ACsGameModeBase_SD : public ACsGameModeBase
{
	GENERATED_BODY()
	
public:
	ACsGameModeBase_SD();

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
	TSubclassOf<ACsAICharacter> AIPawnClass;
	
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TSubclassOf<ACsAIController> AIControllerClass;

	void RespawnAI();
	void HandleWin(ACsPlayerController* PlayerController);
	virtual void BeginPlay() override;
};

