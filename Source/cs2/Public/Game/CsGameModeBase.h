// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CsGameModeBase.generated.h"


UCLASS()
class CS2_API ACsGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
    ACsGameModeBase();
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

	virtual void HandleDeath(AController* DeadController, AController* AttackController);
};
