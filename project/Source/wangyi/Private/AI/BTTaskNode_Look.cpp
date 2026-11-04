// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTaskNode_Look.h"
#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"

EBTNodeResult::Type UBTTaskNode_Look::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	
	
	return EBTNodeResult::InProgress;
}

void UBTTaskNode_Look::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);
	
	
}
