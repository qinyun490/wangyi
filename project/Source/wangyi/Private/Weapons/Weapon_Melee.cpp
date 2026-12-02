// 系统：武器 / 职责：近战武器实现——前摇 → 扇形判定 → 判定帧 → 后摇 / 信号：无 / 方法：Fire, Tick, ResolveSwing / 依赖：AWeapon_Base, UWeapon_DataAsset
// 挂载场景：怪物近战武器蓝图

#include "Weapons/Weapon_Melee.h"

#include "CollisionShape.h"
#include "DrawDebugHelpers.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Weapons/Weapon_DataAsset.h"

AWeapon_Melee::AWeapon_Melee()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AWeapon_Melee::Fire(FVector StartLocation, FVector AimDirection)
{
	if (!WeaponData) return;

	// 挥砍中不接受新指令（前摇+判定+后摇是一整个动作，不能中途重来）
	if (SwingPhase != EMeleeSwingPhase::Idle) return;

	// 挥砍节奏由冷却限制（RateOfFire = 每秒挥砍次数）
	if (FireCooldownTimer < 1.0f / FMath::Max(0.01f, WeaponData->RateOfFire)) return;

	FireCooldownTimer = 0.f;
	PendingDirection = AimDirection.GetSafeNormal();
	PendingOrigin = StartLocation;
	SwingPhase = EMeleeSwingPhase::Windup;
	PhaseTimer = 0.f;
}

void AWeapon_Melee::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);   // 累加 FireCooldownTimer

	if (!WeaponData || SwingPhase == EMeleeSwingPhase::Idle)
	{
		return;
	}

	PhaseTimer += DeltaTime;

	switch (SwingPhase)
	{
	case EMeleeSwingPhase::Windup:
		// 前摇结束才真正判定：这就是"有前摇"的意义——判定不生效，对方来得及躲
		if (PhaseTimer >= WeaponData->MeleeWindupTime)
		{
			ResolveSwing();
			SwingPhase = EMeleeSwingPhase::Strike;
			PhaseTimer = 0.f;
		}
		break;

	case EMeleeSwingPhase::Strike:
		if (PhaseTimer >= StrikeDuration)
		{
			SwingPhase = EMeleeSwingPhase::Recovery;
			PhaseTimer = 0.f;
		}
		break;

	case EMeleeSwingPhase::Recovery:
		if (PhaseTimer >= WeaponData->MeleeRecoveryTime)
		{
			SwingPhase = EMeleeSwingPhase::Idle;
			PhaseTimer = 0.f;
		}
		break;

	default:
		break;
	}
}

bool AWeapon_Melee::TraceBestPart(UWorld* World, const FVector& Origin, AActor* Target, const FCollisionQueryParams& Params, FHitResult& OutHit) const
{
	// 按目标包围盒从高到低采样：最高的采样点对应头部，最低的对应腿。
	// 先命中的那条就是这一刀实际砍到的部位。
	const FBox Bounds = Target->GetComponentsBoundingBox(true);
	const float TopZ = Bounds.Max.Z;
	const float BottomZ = Bounds.Min.Z;
	const float CenterXY_X = Target->GetActorLocation().X;
	const float CenterXY_Y = Target->GetActorLocation().Y;

	// 命名注（2026-12-02）：原来叫 LayerCount，和 RuinsTacticalMap.cpp 里匿名命名空间常量
	// LayerCount 撞名。加了新源文件后 unity 分组一变，两者被编进同一个 unity 文件，
	// MSVC 的 C4459（声明遮蔽）在本工程是错误，工程就编不过了。改个名，语义不变。
	const int32 SampleLayerCount = FMath::Max(1, ArcSampleLayers);
	const float Margin = (TopZ - BottomZ) * 0.12f;

	for (int32 Layer = 0; Layer < SampleLayerCount; ++Layer)
	{
		const float Alpha = (SampleLayerCount == 1) ? 0.5f : static_cast<float>(Layer) / static_cast<float>(SampleLayerCount - 1);
		const float SampleZ = FMath::Lerp(TopZ - Margin, BottomZ + Margin, Alpha);
		const FVector SamplePoint(CenterXY_X, CenterXY_Y, SampleZ);

		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Origin, SamplePoint, ECollisionChannel::ECC_Pawn, Params))
		{
			if (Hit.GetActor() == Target)
			{
				OutHit = Hit;
				return true;
			}
		}
	}

	return false;
}

void AWeapon_Melee::ResolveSwing()
{
	UWorld* World = GetWorld();
	if (!World || !WeaponData) return;

	AActor* Holder = GetOwner();
	const FVector Origin = Holder ? Holder->GetActorLocation() : PendingOrigin;

	// 只取水平方向：挥砍不该因为抬头/低头而打不到人
	FVector Forward = PendingDirection;
	Forward.Z = 0.f;
	if (Forward.IsNearlyZero())
	{
		Forward = Holder ? Holder->GetActorForwardVector() : FVector::ForwardVector;
		Forward.Z = 0.f;
	}
	Forward = Forward.GetSafeNormal();

	const float HalfAngleCos = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(WeaponData->MeleeArcHalfAngle, 1.f, 180.f)));
	const float Reach = FMath::Max(50.f, WeaponData->MaxRange);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (Holder) Params.AddIgnoredActor(Holder);

	// 候选：挥砍距离内的所有 Pawn
	TArray<FOverlapResult> Overlaps;
	const FCollisionShape ReachShape = FCollisionShape::MakeSphere(Reach);
	World->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECollisionChannel::ECC_Pawn, ReachShape, Params);

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!Target || Target == Holder) continue;

		// 扇形过滤：目标必须在挥砍方向的半角之内
		FVector ToTarget = Target->GetActorLocation() - Origin;
		ToTarget.Z = 0.f;
		if (ToTarget.IsNearlyZero()) continue;
		if (FVector::DotProduct(Forward, ToTarget.GetSafeNormal()) < HalfAngleCos) continue;

		// 部位判定：先命中的采样层决定打到哪里（头/躯干/腿）
		FHitResult BestHit;
		if (!TraceBestPart(World, Origin, Target, Params, BestHit))
		{
			continue;
		}

		// 用点伤害把命中信息传给受击方：怪物按"打中哪个部位"乘倍率就靠这个 HitInfo
		const float FinalDamage = WeaponData->Damage * DamageMultiplier;
		FPointDamageEvent DamageEvent(FinalDamage, BestHit, Forward, nullptr);
		Target->TakeDamage(FinalDamage, DamageEvent, GetShooterController(), this);
	}

#if ENABLE_DRAW_DEBUG
	// 画出扇形，方便在关卡里调角度和距离
	const FVector Left = Forward.RotateAngleAxis(WeaponData->MeleeArcHalfAngle, FVector::UpVector) * Reach;
	const FVector Right = Forward.RotateAngleAxis(-WeaponData->MeleeArcHalfAngle, FVector::UpVector) * Reach;
	DrawDebugLine(World, Origin, Origin + Left, FColor::Orange, false, 0.4f, 0, 1.5f);
	DrawDebugLine(World, Origin, Origin + Right, FColor::Orange, false, 0.4f, 0, 1.5f);
#endif
}
