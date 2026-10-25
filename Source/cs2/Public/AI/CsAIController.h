// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "CsAIController.generated.h"

/**
 * 
 */
UCLASS()
class CS2_API ACsAIController : public AAIController
{
	GENERATED_BODY()
	
public:
	UPROPERTY(EditAnywhere, Category = "BehaviorTree")
	UBehaviorTree* BehaviorTree;
	
	virtual void OnPossess(APawn* InPawn) override;
	
};
