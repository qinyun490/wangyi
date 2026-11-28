// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"

#include "BTDecorator_HasEnemy.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="已发现敌人"))
class WANGYI_API UBTDecorator_HasEnemy : public UBTDecorator
{
	GENERATED_BODY()
	
public:
	
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
