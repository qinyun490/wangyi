// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Characters/CsCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "CsGameStateBase_SD.generated.h"

class UInputMappingContext;

/**
 * 
 */

UCLASS()
class CS2_API ACsGameStateBase_SD : public AGameStateBase
{
	GENERATED_BODY()
	
public:

	
protected:
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
};