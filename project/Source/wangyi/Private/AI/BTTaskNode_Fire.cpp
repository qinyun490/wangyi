// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTaskNode_Fire.h"
#include "AIController.h"
#include "AI/EnemyCharacter.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Characters/MJEnemyBase.h"
#include "GameFramework/Pawn.h"
#include "Weapons/Weapon_Base.h"
#include "AI/AIDataAsset.h"

namespace
{
	/**
	 * 为什么不开火（2026-12-08）。
	 * 这个节点里有四处**静默 return**（没目标 / 没 AI 参数资产 / 没武器 / 没弹药在换弹），
	 * 真机上"怪物看见玩家却不开火"完全查不到是哪一环 —— 之前守卫那次"不开火"就是因为
	 * WeaponData 为空导致弹药恒 0，日志里一个字都没有，白查了两轮。
	 * 现在每处都打一行（同一只怪 5 秒内最多一条，避免刷屏）。
	 */
	void LogFireBail(AActor* Who, const TCHAR* Reason)
	{
		if (!Who || !Who->GetWorld())
		{
			return;
		}
		static TMap<TWeakObjectPtr<AActor>, double> GLastLogAt;
		constexpr double Interval = 5.0;
		const double Now = Who->GetWorld()->GetTimeSeconds();
		if (const double* Last = GLastLogAt.Find(Who))
		{
			if (Now - *Last < Interval)
			{
				return;
			}
		}
		GLastLogAt.Add(Who, Now);
		if (GLastLogAt.Num() > 128)
		{
			for (auto It = GLastLogAt.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("[Fire] %s 不开火：%s"), *Who->GetName(), Reason);
	}
}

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
		LogFireBail(Character, TEXT("没有目标（CurrentEnemy 为空）"));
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

	if (!Character->AICharacterAsset)
	{
		LogFireBail(Character, TEXT("AI 参数资产为空（AICharacterAsset / UEnemyData 没装上）"));
		return;
	}

	AWeapon_Base* Weapon = Character->CurrentWeapon;
	if (!Weapon)
	{
		LogFireBail(Character, TEXT("没有武器（CurrentWeapon 为空）"));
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
		LogFireBail(Character, TEXT("弹药为空（正在换弹；若一直停在这里，多半是武器没有 WeaponData，弹药永远补不上）"));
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
		// 转体面向目标（2026-12-10）：子弹方向由下面的 AimDirection 决定，但枪口位置/受击表现看的是
		// 角色前向。默认朝向策略是"面朝速度方向"，横着走时开枪会像在打侧后方，所以这一下显式转体。
		Character->FaceTargetYaw(Enemy);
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
