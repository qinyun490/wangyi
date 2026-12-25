// 系统：AI / 职责：侦察型怪物实现——巡逻/号令/突进，发现玩家射信号箭；L0 2026-12-16 起交战时使用近战攻击 / 信号：OnSignalArrowFired / 方法：构造函数设默认数值, FireSignalArrow, TickEnemyBehavior / 依赖：AMJEnemyBase
// 挂载场景：由资源点驻军刷出，沿营地内的 MJPatrolRoute 巡逻

#include "Characters/MJEnemy_Scout.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/MJEnemyIntelSubsystem.h"
#include "Weapons/Weapon_Melee.h"

AMJEnemy_Scout::AMJEnemy_Scout()
{
	// 默认资产：模型/动画（M02 墓穴守卫）＋ DA_Enemy_Scout / DA_AI_Scout
	LoadTypeDefaults(TEXT("Scout"), TEXT("M02"), TEXT("AzureBolt"));
	// L0 2026-12-16 改口径：远程型用弩，其余四型（含侦察型）用近战 → 零资产兜底拿近战武器
	if (!WeaponClass) WeaponClass = AWeapon_Melee::StaticClass();

	// 侦察型：血低、移速最快、视力听力都不错
	MaxHealth = 65.f;
	Health = MaxHealth;
	GoldReward = 12;

	// 感知：较远视力 + 强听力
	SightRadius = 1700.f;
	HearingRadius = 1300.f;

	// 交战距离（2026-12-26 守卫 Caster 档）：CastRange 1000 → 停步 1000*0.85；近战仍是 Caster 的 150
	AttackRange = 850.f;
	MeleeRange = 150.f;

	// 移速走统一入口（内含上限夹紧）：零资产/数据资产之后都会再套一次
	ApplyWalkSpeed(600.f);
}

float AMJEnemy_Scout::ComputeChargeSpeed(float BaseSpeed, float Multiplier, float Cap)
{
	// 乘完还要过上限：上限低于"基础 × 倍率"时结果就是上限（不会冲出上限）
	return FMath::Min(BaseSpeed * FMath::Max(0.f, Multiplier), FMath::Max(0.f, Cap));
}

bool AMJEnemy_Scout::FireSignalArrow(const FVector& TargetLocation)
{
	// 吸引大范围怪物前往落点：统一走情报系统，避免每个子类各写一套
	if (UWorld* World = GetWorld())
	{
		if (UMJEnemyIntelSubsystem* Intel = World->GetSubsystem<UMJEnemyIntelSubsystem>())
		{
			Intel->LureToLocation(this, TargetLocation, SignalRadius);
		}
	}

	OnSignalArrowFired(TargetLocation);
	return true;
}

void AMJEnemy_Scout::TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted)
{
	Super::TickEnemyBehavior(DeltaSeconds, bJustSpotted);

	if (!bJustSpotted)
	{
		return;
	}

	AActor* Target = CurrentEnemy.Get();
	if (!Target)
	{
		return;
	}

	// 需求："发现玩家后会朝玩家射出信号箭，吸引大范围怪物向着信号箭位置移动，
	//        同时本身射完箭矢后快速朝玩家移动并攻击玩家"
	FireSignalArrow(Target->GetActorLocation());

	// 射完就突进：提高移速。**幂等** —— bCharged 一旦置位，后续任何一次触发都不会再改速度，
	// 堵住"反复触发把 600 累乘成 900、1350…"这类隐患（也不怕以后有人重置 bHasSpottedPlayer）。
	// 上限用**突进自己的 ChargeSpeedCap**（默认 650）：常规上限 500 会把这个 1.5 倍抹平，
	// 那条"射完突进"的设计就白写了；650 仍低于玩家冲刺 950，不会冲出"怪物太快"的口径。
	if (!bCharged)
	{
		bCharged = true;
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			ApplyWalkSpeed(
				ComputeChargeSpeed(Movement->MaxWalkSpeed, ChargeSpeedMultiplier, ChargeSpeedCap),
				ChargeSpeedCap);
		}
	}
}
