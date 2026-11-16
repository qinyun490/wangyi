// 系统：AI / 职责：侦察型怪物实现 / 信号：OnSignalArrowFired / 方法：构造函数设默认数值, FireSignalArrow / 依赖：AMJEnemyBase
// 挂载场景：由资源点驻军刷出，沿营地内的 MJPatrolRoute 巡逻

#include "Characters/MJEnemy_Scout.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/MJEnemyIntelSubsystem.h"
#include "Weapons/Weapon_Shooting.h"

AMJEnemy_Scout::AMJEnemy_Scout()
{
	// 默认资产：模型/动画（M02 墓穴守卫）＋ DA_Enemy_Scout / DA_AI_Scout
	LoadTypeDefaults(TEXT("Scout"), TEXT("M02"), TEXT("AzureBolt"));
	// 零资产兜底：侦察型拿弓（远程）
	if (!WeaponClass) WeaponClass = AWeapon_Shooting::StaticClass();

	// 侦察型：血低、移速最快、视力听力都不错、无甲
	MaxHealth = 65.f;
	Health = MaxHealth;
	GoldReward = 12;

	HeadArmor = EArmorLevel::None;
	TorsoArmor = EArmorLevel::None;
	LimbArmor = EArmorLevel::None;

	// 感知：较远视力 + 强听力
	SightRadius = 1700.f;
	HearingRadius = 1300.f;

	// 弓箭：中距离射击
	AttackRange = 900.f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 600.f;
	}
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

	// 射完就突进：提高移速（一次性，避免反复叠加）
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed *= ChargeSpeedMultiplier;
	}
}
