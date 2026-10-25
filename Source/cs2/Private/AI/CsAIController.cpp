// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsAIController.h"


void ACsAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	
	RunBehaviorTree(BehaviorTree);
}

