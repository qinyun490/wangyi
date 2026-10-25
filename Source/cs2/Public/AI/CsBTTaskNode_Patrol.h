// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "CsBTTaskNode_Patrol.generated.h"

UCLASS()
class CS2_API UCsBTTaskNode_Patrol : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UCsBTTaskNode_Patrol();

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

	/** 以当前位置为中心,随机找一个可达点的搜索半径 */
	UPROPERTY(EditAnywhere, Category = "Patrol", meta = (DisplayName = "巡逻半径"))
	float PatrolRadius = 200.0f;

	/** 距目标点多近算"到了" */
	UPROPERTY(EditAnywhere, Category = "Patrol", meta = (DisplayName = "到达半径"))
	float AcceptanceRadius = 100.0f;
};