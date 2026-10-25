// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTTaskNode_MoveToLast.h"
#include "AIController.h"                         
#include "AI/CsAICharacter.h"
#include "Navigation/PathFollowingComponent.h"    
#include "GameFramework/Pawn.h"

UCsBTTaskNode_MoveToLast::UCsBTTaskNode_MoveToLast()
{
	bNotifyTick = true;
}

EBTNodeResult::Type UCsBTTaskNode_MoveToLast::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	EPathFollowingRequestResult::Type MoveResult = AIController->MoveToLocation(Character->LastLocation, 100);
	
	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		Character->bHasLastLocation = false;
		return EBTNodeResult::Succeeded;
	}

	if (MoveResult == EPathFollowingRequestResult::Failed)
	{
		Character->bHasLastLocation = false;
		return EBTNodeResult::Failed;
	}
	
	return EBTNodeResult::InProgress;
}

void UCsBTTaskNode_MoveToLast::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIController->GetPawn());
	if (!Character)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		Character->bHasLastLocation = false;
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}
