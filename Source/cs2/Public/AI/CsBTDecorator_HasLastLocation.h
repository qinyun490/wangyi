// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "CsBTDecorator_HasLastLocation.generated.h"

/**
 * 
 */
UCLASS()
class CS2_API UCsBTDecorator_HasLastLocation : public UBTDecorator
{
	GENERATED_BODY()
public:
	
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
