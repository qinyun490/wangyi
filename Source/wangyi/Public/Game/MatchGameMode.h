// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MatchGameMode.generated.h"


UCLASS(meta=(DisplayName="对局模式"))
class WANGYI_API AMatchGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
    AMatchGameMode();
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

	virtual void HandleDeath(AController* DeadController, AController* AttackController);
};
