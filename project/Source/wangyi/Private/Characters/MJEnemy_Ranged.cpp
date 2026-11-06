// 系统：AI / 职责：远程型怪物实现 / 信号：无 / 方法：构造函数设默认数值 / 依赖：AMJEnemyBase
// 挂载场景：由巡逻队 / 资源点驻军刷出

#include "Characters/MJEnemy_Ranged.h"

#include "GameFramework/CharacterMovementComponent.h"

AMJEnemy_Ranged::AMJEnemy_Ranged()
{
	// 远程型：血量低、视力很远、听力差、无甲、拿弩
	MaxHealth = 55.f;
	Health = MaxHealth;
	GoldReward = 10;

	HeadArmor = EArmorLevel::None;
	TorsoArmor = EArmorLevel::Light;
	LimbArmor = EArmorLevel::None;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 380.f;
	}
}
