// 系统：AI / 职责：行为树攻击任务——巡逻队五型怪走守卫同款连段/施法（DriveStrikeCombat），其余敌人保留原武器开火 / 信号：无 / 方法：ExecuteTask, TickTask, AbortTask / 依赖：UBTTaskNode, AMJEnemyBase, AEnemyCharacter, AWeapon_Base
// 挂载场景：BT_MJEnemy 的攻击节点；L0 2026-12-26「巡逻队怪物攻击方式与已有的怪物一致」方案 B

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

	/**
	 * 进入战斗但没出手的自证（L0 2026-12-16）：每只怪 10 秒最多一条，一条看清
	 * 目标 / 距离 / 是否在守卫风格攻击中 / 当前武器 / 弹药 —— 有它就不必再猜断在哪一环。
	 */
	void LogAtkState(AMJEnemyBase* Enemy, AActor* Target, bool bStrikeActive)
	{
		if (!Enemy || !Target || !Enemy->GetWorld())
		{
			return;
		}
		static TMap<TWeakObjectPtr<AActor>, double> GLastAtkLogAt;
		constexpr double Interval = 10.0;
		const double Now = Enemy->GetWorld()->GetTimeSeconds();
		if (const double* Last = GLastAtkLogAt.Find(Enemy))
		{
			if (Now - *Last < Interval)
			{
				return;
			}
		}
		GLastAtkLogAt.Add(Enemy, Now);
		if (GLastAtkLogAt.Num() > 128)
		{
			for (auto It = GLastAtkLogAt.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
		const AWeapon_Base* Weapon = Enemy->GetCurrentWeapon();
		const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Target->GetActorLocation());
		UE_LOG(LogTemp, Display, TEXT("[Atk] %s 状态：目标=%s 距离=%.0f 风格=%d 攻击中=%d 武器=%s 弹药=%d"),
			*Enemy->GetName(), *Target->GetName(), Distance, int32(Enemy->CombatStyle), bStrikeActive ? 1 : 0,
			Weapon ? *Weapon->GetName() : TEXT("<无>"), Weapon ? Weapon->GetCurrentAmmo() : 0);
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

EBTNodeResult::Type UBTTaskNode_Fire::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	// 任务被行为树打断时：正在挥/施法的巡逻怪要收招并把冷却算上，别把攻击态留在身上
	if (AAIController* AIController = OwnerComp.GetAIOwner())
	{
		if (AMJEnemyBase* MJEnemy = Cast<AMJEnemyBase>(AIController->GetPawn()))
		{
			if (MJEnemy->IsStrikeActive())
			{
				MJEnemy->EndStrike();
			}
		}
	}
	return Super::AbortTask(OwnerComp, NodeMemory);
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

	// ===== 巡逻队五型怪：与关卡守卫 ARuinsPatrolGuard 同一套攻击流程（L0 2026-12-26）=====
	// 目标选择/感知/编队直驱不动：只有 CurrentEnemy 有效的成员才进到这里；由 DriveStrikeCombat 驱动
	// TryBeginStrike / TickStrike / EndStrike（含前摇、多段命中、特殊技、法术弹/激光），不再走一次性 PerformMelee 或弩射击。
	if (AMJEnemyBase* MJEnemy = Cast<AMJEnemyBase>(Character))
	{
		if (!Enemy)
		{
			if (MJEnemy->IsStrikeActive())
			{
				MJEnemy->EndStrike();
			}
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
			return;
		}
		LogAtkState(MJEnemy, Enemy, MJEnemy->IsStrikeActive());
		if (MJEnemy->DriveStrikeCombat(AIController, Enemy, DeltaSeconds))
		{
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		}
		return;
	}

	// ===== 以下为守卫（ARuinsPatrolGuard）等非 AMJEnemyBase 敌人的原有武器开火链路，保持原样 =====
	if (!Enemy)
	{
		LogFireBail(Character, TEXT("没有目标（CurrentEnemy 为空）"));
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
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
