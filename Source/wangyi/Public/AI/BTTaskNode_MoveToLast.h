// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_MoveToLast.generated.h"

/**
 * 
 */
UCLASS(meta=(DisplayName="前往最后目击位置"))
class WANGYI_API UBTTaskNode_MoveToLast : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	UBTTaskNode_MoveToLast();
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;	
};
