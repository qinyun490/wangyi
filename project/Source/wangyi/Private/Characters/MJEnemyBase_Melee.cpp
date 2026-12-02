// 系统：战斗 / 职责：怪物近战结算（距离/冷却判定、前摇后命中、120° 身前判定，伤害走 TakeDamage 套部位倍率） / 信号：无 / 方法：IsMeleeReady, CanMelee, PerformMelee, ResolveMeleeHit / 依赖：AMJEnemyBase, UWorld, FTimerHandle
// 挂载场景：由 UBTTaskNode_Fire 在近距离优先调用；从 MJEnemyBase.cpp 拆出（2026-12-02，原文件超 400 行）

#include "Characters/MJEnemyBase.h"

#include "Engine/World.h"
#include "Engine/EngineTypes.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"


bool AMJEnemyBase::IsMeleeReady(float Distance, float Range, double NowSeconds, double NextTimeSeconds)
{
	// 纯函数：不碰世界，自动化测试可以直接算边界
	return Range > 0.f && Distance <= Range && NowSeconds >= NextTimeSeconds;
}

bool AMJEnemyBase::CanMelee(AActor* Target) const
{
	// 没有世界（CDO/未挂载）就没有统一时钟，直接判否——否则会在 CDO 上读到无意义的时间
	const UWorld* World = GetWorld();
	if (!World || MeleeRange <= 0.f || IsDying() || Health <= 0.f)
	{
		return false;
	}

	if (!IsValid(Target) || Target == this || Target->IsActorBeingDestroyed())
	{
		return false;
	}

	// 目标得"还能吃伤害"：已经死了的就别砍了（否则会对着一具尸体反复挥空）
	if (const ACombatCharacter* TargetChar = Cast<ACombatCharacter>(Target))
	{
		if (TargetChar->Health <= 0.f)
		{
			return false;
		}
	}

	const float Distance = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation());
	return IsMeleeReady(Distance, MeleeRange, World->GetTimeSeconds(), NextMeleeTime);
}

void AMJEnemyBase::PerformMelee(AActor* Target)
{
	UWorld* World = GetWorld();
	if (!World || !CanMelee(Target))
	{
		return;
	}

	// 冷却从"挥出去"就开始算（不是命中时），否则前摇长的那一型会越打越慢
	NextMeleeTime = World->GetTimeSeconds() + FMath::Max(0.f, MeleeInterval);

	// 面向目标：不转身就挥，画面和"身前 120°"判定会对不上
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const FRotator Facing(0.f, ToTarget.Rotation().Yaw, 0.f);
	SetActorRotation(Facing);
	if (AController* OwnerController = GetController())
	{
		OwnerController->SetControlRotation(Facing);
	}

	// 复用已有的单节点攻击动画池（AMJEnemyBase::AttackAnimations），不另写一套动画逻辑
	PlayAttackAnimation();

	if (MeleeWindup > 0.f)
	{
		// 前摇期间这只怪可能已经死了/被销毁：用弱引用兜住，别回调到野指针
		TWeakObjectPtr<AMJEnemyBase> WeakThis(this);
		TWeakObjectPtr<AActor> WeakTarget(Target);
		FTimerHandle WindupHandle;
		World->GetTimerManager().SetTimer(WindupHandle, FTimerDelegate::CreateLambda([WeakThis, WeakTarget]()
		{
			if (AMJEnemyBase* Self = WeakThis.Get())
			{
				Self->ResolveMeleeHit(WeakTarget.Get());
			}
		}), MeleeWindup, false);
	}
	else
	{
		ResolveMeleeHit(Target);
	}
}

void AMJEnemyBase::ResolveMeleeHit(AActor* Target)
{
	if (IsDying() || Health <= 0.f || !IsValid(Target) || Target->IsActorBeingDestroyed() || MeleeRange <= 0.f)
	{
		return;
	}

	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	const float Distance = ToTarget.Size2D();
	// 前摇期间对方跑出范围就不算命中；给 10% 余量，避免"擦边站着却被判空"
	if (Distance > MeleeRange * 1.1f)
	{
		return;
	}

	// 身前 120°：半角 60°，点积 >= cos(60°) = 0.5
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Direction = ToTarget.GetSafeNormal2D();
	if (Forward.IsNearlyZero() || Direction.IsNearlyZero() || FVector::DotProduct(Forward, Direction) < 0.5f)
	{
		return;
	}

	// 走 TakeDamage：这样会自然套上目标自己的部位倍率。
	// 命中点取目标身体中心、部位按躯干算——近战乱砍砍不到头，别让它白拿 2 倍头伤。
	FHitResult Hit;
	Hit.ImpactPoint = Target->GetActorLocation();
	Hit.Location = Hit.ImpactPoint;
	Hit.ImpactNormal = -Forward;
	FPointDamageEvent DamageEvent(MeleeDamage * GetVariantDamageMultiplier(), Hit, Forward, nullptr);
	Target->TakeDamage(MeleeDamage * GetVariantDamageMultiplier(), DamageEvent, GetController(), this);

	// 自证日志：和 [Fire] 一样，只有真的结算了才打，方便真机上一眼确认近战真的在发生
	UE_LOG(LogTemp, Display, TEXT("[Melee] %s 近战命中 %s（%.0f）"),
		*GetName(), *Target->GetName(), MeleeDamage * GetVariantDamageMultiplier());
}

