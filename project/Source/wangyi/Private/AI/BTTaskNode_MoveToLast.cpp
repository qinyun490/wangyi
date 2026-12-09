// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTaskNode_MoveToLast.h"
#include "AIController.h"                         
#include "AI/EnemyCharacter.h"
#include "Navigation/PathFollowingComponent.h"    
#include "GameFramework/Pawn.h"
#include "Systems/RuinsPerfStats.h"

UBTTaskNode_MoveToLast::UBTTaskNode_MoveToLast()
{
	bNotifyTick = true;
}

EBTNodeResult::Type UBTTaskNode_MoveToLast::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	++GRuinsPerf.PathRequests;
	EPathFollowingRequestResult::Type MoveResult = AIController->MoveToLocation(Character->LastLocation, 100);
	
	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		Character->bHasLastLocation = false;
		return EBTNodeResult::Succeeded;
	}

	if (MoveResult == EPathFollowingRequestResult::Failed)
	{
		++GRuinsPerf.PathFindFailures;
		Character->bHasLastLocation = false;
		return EBTNodeResult::Failed;
	}
	
	return EBTNodeResult::InProgress;
}

void UBTTaskNode_MoveToLast::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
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
