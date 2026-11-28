// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "BTDecorator_HasLastLocation.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="有最后目击位置"))
class WANGYI_API UBTDecorator_HasLastLocation : public UBTDecorator
{
	GENERATED_BODY()
public:
	
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
