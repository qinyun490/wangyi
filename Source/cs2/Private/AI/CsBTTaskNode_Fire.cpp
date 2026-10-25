// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsBTTaskNode_Fire.h"
#include "AIController.h"
#include "AI/CsAICharacter.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "Weapons/Weapon_Base.h"
#include "AI/AIDataAsset.h"

UCsBTTaskNode_Fire::UCsBTTaskNode_Fire()
{
	bNotifyTick = true;
}

EBTNodeResult::Type UCsBTTaskNode_Fire::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;
	
	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	ACsAICharacter* Character = Cast<ACsAICharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	Character->BurstShotsFired = 0;
	Character->BurstCooldownTimer = 0.0f;

	return EBTNodeResult::InProgress;
}

void UCsBTTaskNode_Fire::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return;

	ACsAICharacter* Character = Cast<ACsAICharacter>(AIPawn);
	if (!Character) return;

	AActor* Enemy = Character->CurrentEnemy.Get();
	if (!Enemy)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	if (!Character->AICharacterAsset) return;

	AWeapon_Base* Weapon = Character->CurrentWeapon;
	if (!Weapon)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	if (Weapon->GetCurrentAmmo() <= 0)
	{
		if (!Weapon->IsReloading())
		{
			Weapon->Reload();
		}
		return;
	}

	Character->BurstCooldownTimer += DeltaSeconds;

	if (Character->BurstShotsFired > 0 && Character->BurstCooldownTimer < Character->AICharacterAsset->BurstInterval)
	{
		return;
	}

	if (Character->BurstShotsFired < Character->AICharacterAsset->BurstShots)
	{
		FVector StartLocation = Character->GetActorLocation();
		FRotator AimRot = (Enemy->GetActorLocation() - StartLocation).Rotation();
		AimRot.Yaw += Character->CurrentYawOffset;
		AimRot.Pitch += Character->CurrentPitchOffset;
		FVector AimDirection = AimRot.Vector();

		Weapon->Fire(StartLocation, AimDirection);
		Weapon->StopFire();   

		Character->BurstShotsFired++;
	}
	else
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}
