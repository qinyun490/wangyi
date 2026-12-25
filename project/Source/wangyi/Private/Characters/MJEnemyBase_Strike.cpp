// 系统：战斗·AI / 职责：巡逻队五型怪的守卫同款攻击流程（TryBeginStrike/BeginStrike/TickStrike/ResolveStrike/EndStrike、前摇与多段命中、特殊技、法术弹/激光/蓄力灯、Caster 保持距离与追击兜底） / 信号：无 / 方法：CanSeeTarget, GetStrikeRange, TryBeginStrike, TickStrike, EndStrike, DriveStrikeCombat / 依赖：AMJEnemyBase, ARuinsBossBeam, ARuinsSpellBolt, ARuinsMagicFlash, ASurvivalGameMode, AAIController
// 挂载场景：由 UBTTaskNode_Fire 对 AMJEnemyBase 每帧调用 DriveStrikeCombat；规则逐行对齐 Private/AI/RuinsPatrolGuard.cpp（BeginStrike/TickStrike/ResolveStrike/EndStrike）。
// 有意差异：巡逻怪是服务器权威的单机表现，未加守卫的 AttackPlayback 复制与 OnRep；激光/法术弹/闪光/伤害本身同一套 Actor 与公式。

#include "Characters/MJEnemyBase.h"

#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Gameplay/RuinsRitual.h"
#include "Kismet/GameplayStatics.h"

bool AMJEnemyBase::CanSeeTarget(const ACombatCharacter* Target, float Radius) const
{
	if (!IsValid(Target) || Target->Health <= 0.f || Target->IsActorBeingDestroyed()
		|| GetSquaredDistanceTo(Target) > FMath::Square(FMath::Max(0.f, Radius)))
	{
		return false;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyStrikeSight), false, this);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Query)
		|| Hit.GetActor() == Target;
}

float AMJEnemyBase::GetStrikeRange() const
{
	return GetStrikeRangeFor(CombatStyle, SpecialAnimation != nullptr, CastRange, MeleeRange);
}

bool AMJEnemyBase::TryBeginStrike(AActor* Target)
{
	/// 对齐 ARuinsPatrolGuard::TryBeginStrike 的前置条件（除了不再绑定守卫自己的遭遇状态机）
	UWorld* World = GetWorld();
	if (!World || Health <= 0.f || IsDying() || bStrikeActive)
	{
		return false;
	}
	ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>();
	if (!Mode || !Mode->IsRunning())
	{
		return false;
	}
	ACombatCharacter* Player = Cast<ACombatCharacter>(Target);
	if (!IsValid(Player) || Player->Health <= 0.f || Player != Mode->GetRunPlayer() || !Mode->IsActiveRaidPlayer(Player))
	{
		return false;
	}
	if (World->GetTimeSeconds() < NextStrikeTime || !CanSeeTarget(Player, GetStrikeRange()))
	{
		return false;
	}
	BeginStrike(Player);
	return true;
}

void AMJEnemyBase::BeginStrike(ACombatCharacter* Player)
{
	++StrikeAttackNumber;
	const bool bHybrid = IsHybridStyle(CombatStyle);
	bStrikeSpecial = ShouldUseSpecial(CombatStyle, SpecialAnimation != nullptr, GetDistanceTo(Player), MeleeRange, StrikeAttackNumber);
	bStrikeCasting = ShouldCastStrike(CombatStyle, bStrikeSpecial);
	StrikeImpactRange = bStrikeCasting ? CastRange : MeleeRange;
	bStrikeActive = true;

	// 面向目标（Warden 特殊技按守卫偏移角度，让双拳砸地落点与冲击波中心对上）
	const FVector Aim = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!Aim.IsNearlyZero())
	{
		FRotator Facing = Aim.Rotation();
		if (CombatStyle == ERuinsCombatStyle::Warden && bStrikeSpecial)
		{
			Facing.Yaw -= FMath::RadiansToDegrees(FMath::Atan2(76.f, 124.f));
		}
		SetActorRotation(Facing);
	}

	if (bStrikeCasting && CastLight)
	{
		CastLight->SetLightColor(GetCastLightColor(CombatStyle));
		CastLight->SetIntensity(4500.f);
	}

	UAnimSequence* Anim = bStrikeSpecial ? SpecialAnimation.Get() : AttackAnimation.Get();
	StrikeRecoveryEnd = FMath::Max(.1f, MeleeWindup);
	if (Anim)
	{
		if (USkeletalMeshComponent* BodyMesh = GetMesh())
		{
			BodyMesh->PlayAnimation(Anim, false);
			BodyMesh->SetPlayRate(1.f);
		}
		StrikeRecoveryEnd = Anim->GetPlayLength() / FMath::Max(.01f, Anim->RateScale);
	}
	StrikeAttackTime = 0.f;
	StrikeNextImpact = 0;
	StrikeImpactTimes = BuildStrikeImpactTimes(CombatStyle, bStrikeSpecial, Anim != nullptr, StrikeRecoveryEnd, MeleeWindup);

	if (bStrikeCasting && bHybrid && GetWorld())
	{
		// Sentinel / King 特殊技：从身上朝目标架一束 ARuinsBossBeam（命中结算在 TickStrike 的 UpdateBeam 里）
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.Instigator = this;
		const FVector Origin = GetActorLocation() + FVector::UpVector * (GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .55f);
		StrikeBeam = GetWorld()->SpawnActor<ARuinsBossBeam>(Origin, GetActorRotation(), Params);
		if (StrikeBeam)
		{
			StrikeBeam->Aim(Player->GetActorLocation() - Origin, StrikeImpactRange, LaserRadius,
				CombatStyle == ERuinsCombatStyle::King ? FLinearColor(.53f, .09f, 1.f) : FLinearColor(1.f, .46f, .055f));
			StrikeBeam->ForceNetUpdate();
			StrikeRecoveryEnd = FMath::Max(StrikeRecoveryEnd, StrikeImpactTimes.Last() + LaserDuration);
		}
	}
}

bool AMJEnemyBase::TickStrike(AActor* Target, float DeltaSeconds)
{
	ACombatCharacter* Player = Cast<ACombatCharacter>(Target);
	UWorld* World = GetWorld();
	ASurvivalGameMode* Mode = World ? World->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
	if (!bStrikeActive || Health <= 0.f || IsDying() || !IsValid(Player) || Player->Health <= 0.f
		|| !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player))
	{
		return true;
	}
	StrikeAttackTime += DeltaSeconds;
	while (StrikeNextImpact < StrikeImpactTimes.Num() && StrikeAttackTime >= StrikeImpactTimes[StrikeNextImpact]
		&& Mode->IsRunning() && Player->Health > 0.f)
	{
		ResolveStrike(Player);
		++StrikeNextImpact;
	}
	if (IsValid(StrikeBeam))
	{
		StrikeBeam->UpdateBeam(Player, MeleeDamage, DeltaSeconds);
	}
	return StrikeAttackTime >= StrikeRecoveryEnd;
}

void AMJEnemyBase::ResolveStrike(ACombatCharacter* Player)
{
	/// 逐行对齐 ARuinsPatrolGuard::ResolveStrike（伤害数值/范围/塔盾与 Warden 冲击波判定都不变）
	if (bStrikeCasting && CastLight)
	{
		CastLight->SetIntensity(500.f);
	}
	if (bStrikeCasting && CombatStyle != ERuinsCombatStyle::Caster)
	{
		if (IsValid(StrikeBeam))
		{
			StrikeBeam->Pulse(LaserDuration);
			StrikeBeam->UpdateBeam(Player, MeleeDamage, 0.f);
		}
		return;
	}
	if (!CanSeeTarget(Player, StrikeImpactRange) && CombatStyle != ERuinsCombatStyle::Warden)
	{
		return;
	}
	if (bStrikeCasting)
	{
		// Caster：同一颗 ARuinsSpellBolt（速度/伤害/命中判定在它自己里）
		const FVector Start = GetActorLocation() + FVector(0, 0, 35);
		const FVector Aim = (Player->GetActorLocation() - Start).GetSafeNormal();
		FActorSpawnParameters Params;
		Params.Instigator = this;
		if (ARuinsSpellBolt* Bolt = GetWorld()->SpawnActor<ARuinsSpellBolt>(ARuinsSpellBolt::StaticClass(), Start, Aim.Rotation(), Params))
		{
			Bolt->Launch(this, Player, Aim, MeleeDamage, FLinearColor(.05f, .65f, 1.f));
		}
		return;
	}
	if (CombatStyle == ERuinsCombatStyle::Warden)
	{
		FVector Ground = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 5.f);
		if (bStrikeSpecial)
		{
			Ground += GetActorForwardVector() * 124.f + GetActorRightVector() * 76.f;
		}
		else
		{
			Ground += GetActorForwardVector() * MeleeRange * .5f;
		}
		const float ShockRadius = bStrikeSpecial ? 100.f : MeleeRange * .7f;
		if (ARuinsMagicFlash* FX = GetWorld()->SpawnActor<ARuinsMagicFlash>(Ground, FRotator::ZeroRotator))
		{
			FX->Ignite(FLinearColor(.6f, .1f, 1.f), ShockRadius);
		}
		if (!CanSeeTarget(Player, StrikeImpactRange)
			|| FVector::Dist2D(Player->GetActorLocation(), Ground) > ShockRadius + Player->GetCapsuleComponent()->GetScaledCapsuleRadius())
		{
			return;
		}
	}
	const float Scale = CombatStyle == ERuinsCombatStyle::King ? .55f : (bStrikeSpecial ? 1.4f : 1.f);
	UGameplayStatics::ApplyDamage(Player, MeleeDamage * Scale, GetController(), this, nullptr);
}

void AMJEnemyBase::EndStrike()
{
	if (UWorld* World = GetWorld())
	{
		NextStrikeTime = World->GetTimeSeconds() + FMath::Max(.1f, MeleeInterval);
	}
	StrikeImpactTimes.Reset();
	bStrikeActive = false;
	ChaseLastDistance = 0.f;
	ChaseLastProgressTime = 0.0;
	if (CastLight)
	{
		CastLight->SetIntensity(0.f);
	}
	ClearStrikeBeam();
	if (!IsDying() && Health > 0.f)
	{
		RestoreWalkAnimation();
	}
}

bool AMJEnemyBase::DriveStrikeCombat(AAIController* AI, AActor* Target, float DeltaSeconds)
{
	if (Health <= 0.f || IsDying())
	{
		return true;
	}
	if (bStrikeActive)
	{
		if (TickStrike(Target, DeltaSeconds))
		{
			EndStrike();
			return true;
		}
		return false;
	}

	UWorld* World = GetWorld();
	ASurvivalGameMode* Mode = World ? World->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
	ACombatCharacter* Player = Cast<ACombatCharacter>(Target);
	const bool bRunActive = World && Mode && Mode->IsRunning() && IsValid(Player) && Player->Health > 0.f
		&& Mode->IsActiveRaidPlayer(Player);
	if (!bRunActive)
	{
		// 对局结束/目标失效：把控制权交回行为树，不在任务里空转
		return true;
	}
	if (TryBeginStrike(Player))
	{
		return false;
	}
	// 冷却未到 / 不在施法或近战距离 / 被遮挡：由这里接手接近（或 Caster 保持距离）
	UpdateStrikeApproach(AI, Player, DeltaSeconds);
	return false;
}

void AMJEnemyBase::UpdateStrikeApproach(AAIController* AI, AActor* Target, float DeltaSeconds)
{
	if (!AI || !IsValid(Target))
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const FVector Self = GetActorLocation();
	const FVector Goal = Target->GetActorLocation();
	const float Distance = FVector::Dist2D(Self, Goal);
	const float Range = GetStrikeRange();

	// Caster 按守卫 KeepDistance 口径拉开：太近时往目标反方向退（直线移动，不依赖导航网格）
	if (CombatStyle == ERuinsCombatStyle::Caster && Distance < KeepDistance && Now >= ChaseNextRetreatTime)
	{
		FVector Away = Self - Goal;
		Away.Z = 0.f;
		if (Away.IsNearlyZero())
		{
			Away = -GetActorForwardVector();
		}
		const FVector Retreat = Self + Away.GetSafeNormal() * FMath::Max(120.f, KeepDistance + 50.f - Distance);
		AI->MoveToLocation(Retreat, 50.f, true, false, false, true, nullptr, true);
		ChaseNextRetreatTime = Now + .75;
		ChaseLastDistance = 0.f;
		ChaseLastProgressTime = 0.0;
		return;
	}
	if (Distance <= Range)
	{
		// 够得着就原地等冷却；同时把追击进度清零，下次目标跑出射程重新计时
		ChaseLastDistance = 0.f;
		ChaseLastProgressTime = 0.0;
		return;
	}

	// 追不上兜底（沿用旧 BTTaskNode_Fire 的 0.75 秒无进展 → 直线 MoveToActor 重追）：
	// 先由行为树的 BTTaskNode_Move 发起寻路；这里只在 0.75 秒里距离没缩短时接手。
	if (ChaseLastProgressTime <= 0.0 || ChaseLastDistance <= 0.f)
	{
		ChaseLastDistance = Distance;
		ChaseLastProgressTime = Now;
		return;
	}
	if (Distance < ChaseLastDistance - 25.f || Distance > ChaseLastDistance + 150.f)
	{
		ChaseLastDistance = Distance;
		ChaseLastProgressTime = Now;
		return;
	}
	if (Now - ChaseLastProgressTime >= .75)
	{
		ChaseLastProgressTime = Now;
		AI->MoveToActor(Target, FMath::Max(50.f, GetPreferredAttackRange()), true, false, false, nullptr, true);
	}
}

void AMJEnemyBase::ClearStrikeBeam()
{
	if (IsValid(StrikeBeam))
	{
		StrikeBeam->Destroy();
	}
	StrikeBeam = nullptr;
}

void AMJEnemyBase::Died()
{
	// 与守卫 Died 对齐：收掉光束/蓄力灯/攻击态，再走父类死亡流程
	StrikeImpactTimes.Reset();
	bStrikeActive = false;
	ClearStrikeBeam();
	if (CastLight)
	{
		CastLight->SetIntensity(0.f);
	}
	Super::Died();
}

void AMJEnemyBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearStrikeBeam();
	Super::EndPlay(EndPlayReason);
}
