// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTTaskNode_Patrol.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Pawn.h"

UCsBTTaskNode_Patrol::UCsBTTaskNode_Patrol()
{
	bNotifyTick = true;
}

EBTNodeResult::Type UCsBTTaskNode_Patrol::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	FVector RandomPoint;
	const bool bFound = UNavigationSystemV1::K2_GetRandomReachablePointInRadius(
		AIPawn, AIPawn->GetActorLocation(), RandomPoint, PatrolRadius);

	if (!bFound) return EBTNodeResult::Failed;
	
	const EPathFollowingRequestResult::Type MoveResult =
		AIController->MoveToLocation(RandomPoint, AcceptanceRadius);

	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		return EBTNodeResult::Succeeded;
	}

	if (MoveResult == EPathFollowingRequestResult::Failed)
	{
		return EBTNodeResult::Failed;
	}
	return EBTNodeResult::InProgress;
}

void UCsBTTaskNode_Patrol::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}