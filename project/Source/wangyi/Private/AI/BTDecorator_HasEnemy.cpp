// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTDecorator_HasEnemy.h"
#include "AI/EnemyCharacter.h"
#include "AIController.h"

bool UBTDecorator_HasEnemy::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return false;
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character) return false;
	
	return Character->CurrentEnemy.IsValid();
}
