// 系统：数据 / 职责：怪物类型体系的伤害结算规则实现——部位倍率与伤害解析 / 信号：无 / 方法：GetHitPartMultiplier, ResolvePartDamage / 依赖：MJEnemyTypes.h
// 挂载场景：被 UEnemyData / AMJEnemyBase 共同引用

#include "Data/MJEnemyTypes.h"

float GetHitPartMultiplier(EHitPart Part)
{
	switch (Part)
	{
	case EHitPart::Head:
		return 2.0f;   // 头部双倍受伤
	case EHitPart::Limb:
		return 0.7f;   // 四肢等部位 0.7
	case EHitPart::Torso:
	default:
		return 1.0f;   // 躯干正常
	}
}

float ResolvePartDamage(float BaseDamage, EHitPart Part)
{
	if (BaseDamage <= 0.f)
	{
		return 0.f;
	}

	return BaseDamage * GetHitPartMultiplier(Part);
}
