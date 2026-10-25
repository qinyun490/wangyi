// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTTaskNode_Move.h"
#include "AIController.h"
#include "AI/CsAICharacter.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"

EBTNodeResult::Type UCsBTTaskNode_Move::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;
	
	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	AActor* Enemy = Character->CurrentEnemy.Get();
	if (!Enemy) return EBTNodeResult::Failed;
	
	FVector Start = AIPawn->GetActorLocation();
	FVector End = Enemy->GetActorLocation();
	
	DrawDebugLine(AIPawn->GetWorld(), Start, End, FColor::Red, false, 1.0f);
	AIController->MoveToActor(Enemy, 500.0f);
	
	return EBTNodeResult::Succeeded;
}
