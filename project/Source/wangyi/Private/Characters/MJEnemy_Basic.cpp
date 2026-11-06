// 系统：AI / 职责：基础型怪物实现 / 信号：无 / 方法：构造函数设默认数值 / 依赖：AMJEnemyBase
// 挂载场景：由 AIPoint / 巡逻队 / 资源点驻军刷出

#include "Characters/MJEnemy_Basic.h"

#include "GameFramework/CharacterMovementComponent.h"

AMJEnemy_Basic::AMJEnemy_Basic()
{
	// 基础型：血量低、视力近、听力强、无甲、拿剑近战
	MaxHealth = 60.f;
	Health = MaxHealth;
	GoldReward = 8;

	HeadArmor = EArmorLevel::None;
	TorsoArmor = EArmorLevel::None;
	LimbArmor = EArmorLevel::None;

	// 感知：视力近、听力强——基础型是靠"听"发现玩家的
	SightRadius = 600.f;
	HearingRadius = 1200.f;

	// 近战：必须贴到剑够得着的距离
	AttackRange = 150.f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 420.f;
	}
}
