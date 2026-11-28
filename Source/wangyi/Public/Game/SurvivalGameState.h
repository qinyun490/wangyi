// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "SurvivalGameState.generated.h"

class UInputMappingContext;

/**
 * 
 */

UCLASS(meta=(DisplayName="生存撤离状态"))
class WANGYI_API ASurvivalGameState : public AGameStateBase
{
	GENERATED_BODY()
	
public:

	
protected:
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
};