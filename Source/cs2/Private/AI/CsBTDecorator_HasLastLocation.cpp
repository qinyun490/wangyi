// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTDecorator_HasLastLocation.h"
#include "AI/CsAICharacter.h"
#include "AIController.h"

bool UCsBTDecorator_HasLastLocation::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp,
	uint8* NodeMemory) const
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return false;
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIController->GetPawn());
	if (!Character) return false;
	
	return Character->bHasLastLocation;
}
