// 系统：数据 / 职责：敌人数据资产实现 / 信号：无 / 方法：GetDamageMultiplierForPart / 依赖：UEnemyData.h, MJEnemyTypes.h
// 挂载场景：作为 DataAsset 实例被 AMJEnemyBase 及其 5 个子类引用

#include "Data/UEnemyData.h"

float UEnemyData::GetDamageMultiplierForPart(EHitPart Part) const
{
	switch (Part)
	{
	case EHitPart::Head:
		return HeadDamageMultiplier;
	case EHitPart::Limb:
		return LimbDamageMultiplier;
	case EHitPart::Torso:
	default:
		return TorsoDamageMultiplier;
	}
}
