// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "CsBTTaskNode_MoveToLast.generated.h"

/**
 * 
 */
UCLASS()
class CS2_API UCsBTTaskNode_MoveToLast : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	UCsBTTaskNode_MoveToLast();
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;	
};
