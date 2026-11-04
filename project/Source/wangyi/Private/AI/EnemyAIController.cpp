// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/EnemyAIController.h"


void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	
	RunBehaviorTree(BehaviorTree);
}

