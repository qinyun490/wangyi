// 系统：AI / 职责：侦察型怪物实现 / 信号：OnSignalArrowFired / 方法：构造函数设默认数值, FireSignalArrow / 依赖：AMJEnemyBase
// 挂载场景：由资源点驻军刷出，沿营地内的 MJPatrolRoute 巡逻

#include "Characters/MJEnemy_Scout.h"

#include "GameFramework/CharacterMovementComponent.h"

AMJEnemy_Scout::AMJEnemy_Scout()
{
	// 侦察型：血低、移速最快、视力听力都不错、无甲
	MaxHealth = 65.f;
	Health = MaxHealth;
	GoldReward = 12;

	HeadArmor = EArmorLevel::None;
	TorsoArmor = EArmorLevel::None;
	LimbArmor = EArmorLevel::None;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 600.f;
	}
}

bool AMJEnemy_Scout::FireSignalArrow(const FVector& TargetLocation)
{
	// 信号箭的"吸引大范围怪物"由仇恨/情报系统统一广播，
	// 这里只负责落点与表现，避免每个子类各自实现一套吸引逻辑。
	OnSignalArrowFired(TargetLocation);
	return true;
}
