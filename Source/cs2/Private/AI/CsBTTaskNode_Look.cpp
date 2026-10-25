// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTTaskNode_Look.h"
#include "AI/CsAICharacter.h"
#include "AI/CsAIController.h"

EBTNodeResult::Type UCsBTTaskNode_Look::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	
	
	return EBTNodeResult::InProgress;
}

void UCsBTTaskNode_Look::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);
	
	
}
