// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_Fire.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="向目标开火"))
class WANGYI_API UBTTaskNode_Fire : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	UBTTaskNode_Fire();
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;	
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
