// 系统：数据 / 职责：怪物类型体系的伤害结算规则实现 / 信号：无 / 方法：GetHitPartMultiplier, GetArmorDamageScale, ResolvePartDamage / 依赖：MJEnemyTypes.h
// 挂载场景：被 UEnemyData / AWeapon_DataAsset / AMJEnemyBase 共同引用

#include "Data/MJEnemyTypes.h"

#define LOCTEXT_NAMESPACE "MJEnemyTypes"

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

float GetArmorDamageScale(EArmorLevel Armor, EArmorLevel Penetration)
{
	const uint8 ArmorValue = static_cast<uint8>(Armor);
	const uint8 PenetrationValue = static_cast<uint8>(Penetration);

	if (ArmorValue > PenetrationValue)
	{
		// 穿甲不够：打不穿，一点伤害都不造成
		return 0.f;
	}

	if (ArmorValue == PenetrationValue)
	{
		// 刚好够：打穿但衰减
		return 0.75f;
	}

	// 穿甲高于护甲：全额
	return 1.f;
}

float ResolvePartDamage(float BaseDamage, EArmorLevel Penetration, EArmorLevel PartArmor, EHitPart Part)
{
	if (BaseDamage <= 0.f)
	{
		return 0.f;
	}

	return BaseDamage * GetArmorDamageScale(PartArmor, Penetration) * GetHitPartMultiplier(Part);
}

FText GetArmorLevelText(EArmorLevel Level)
{
	switch (Level)
	{
	case EArmorLevel::Light:  return LOCTEXT("ArmorLight", "轻甲");
	case EArmorLevel::Medium: return LOCTEXT("ArmorMedium", "中甲");
	case EArmorLevel::Heavy:  return LOCTEXT("ArmorHeavy", "重甲");
	case EArmorLevel::None:
	default:                  return LOCTEXT("ArmorNone", "无甲");
	}
}

#undef LOCTEXT_NAMESPACE
