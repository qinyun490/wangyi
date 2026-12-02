// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTaskNode_Fire.h"
#include "AIController.h"
#include "AI/EnemyCharacter.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Characters/MJEnemyBase.h"
#include "GameFramework/Pawn.h"
#include "Weapons/Weapon_Base.h"
#include "AI/AIDataAsset.h"

UBTTaskNode_Fire::UBTTaskNode_Fire()
{
	bNotifyTick = true;
}

EBTNodeResult::Type UBTTaskNode_Fire::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;
	
	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	Character->BurstShotsFired = 0;
	Character->BurstCooldownTimer = 0.0f;

	return EBTNodeResult::InProgress;
}

void UBTTaskNode_Fire::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return;

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	if (!Character) return;

	AActor* Enemy = Character->CurrentEnemy.Get();
	if (!Enemy)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	// ==== 近战优先（2026-12-02）====
	// 就近有目标就先砍一刀，再考虑开火。放在弹药/换弹判定之前是有意的：
	// 远程型"没子弹 → 换弹 → return"那条路会一直卡住，贴脸时连还手都没有；
	// 近战走的是 AMJEnemyBase 的独立实现，不吃武器状态。
	// 五种怪共用这一处，所以不用改二进制行为树 BT_MJEnemy。
	// 注意这里是 TickTask（返回 void）：用 FinishLatentTask(Succeeded) 结束本节点，
	// 让行为树下一帧重新进节点——冷却没好的话 CanMelee 为 false，自然落到下面的开火逻辑。
	if (AMJEnemyBase* MJEnemy = Cast<AMJEnemyBase>(Character))
	{
		if (MJEnemy->CanMelee(Enemy))
		{
			MJEnemy->PerformMelee(Enemy);
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
			return;
		}
	}

	if (!Character->AICharacterAsset) return;

	AWeapon_Base* Weapon = Character->CurrentWeapon;
	if (!Weapon)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	// 只有需要弹药的武器才做弹药/换弹检查。
	// 近战武器的 GetCurrentAmmo() 恒为 0（基类默认值），照原样写会让近战型怪
	// 一直卡在"没子弹 → 换弹 → 返回"，永远轮不到 Fire。
	if (Weapon->UsesAmmo() && Weapon->GetCurrentAmmo() <= 0)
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

		// 开火前先播一段攻击动作：敌人没有动画蓝图，用的是单节点动画池（AMJEnemyBase::AttackAnimations）
		Character->PlayAttackAnimation();
		Weapon->Fire(StartLocation, AimDirection);
		Weapon->StopFire();   

		// 自证日志：只有"真的走到 Fire()"才会打。2026-11-25 加——
		// 之前守卫会"发现玩家 → 切战斗树"，但 WeaponData 为空导致弹药恒为 0，
		// 一直卡在"没子弹 → 换弹"，从来没到过这一行，而静态检查完全看不出来。
		UE_LOG(LogTemp, Display, TEXT("[Fire] %s 开火 → %s"), *Character->GetName(), *Enemy->GetName());

		Character->BurstShotsFired++;
	}
	else
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}
