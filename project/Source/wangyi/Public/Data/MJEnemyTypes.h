// 系统：数据 / 职责：怪物类型体系的公共枚举与伤害结算规则——护甲/穿甲分级、受击部位倍率、伤害解析 / 信号：无 / 方法：GetHitPartMultiplier, GetArmorDamageScale, ResolvePartDamage / 依赖：无（纯类型与纯函数）
// 挂载场景：被 UEnemyData / AWeapon_DataAsset / AMJEnemyBase 共同引用
#pragma once

#include "CoreMinimal.h"
#include "MJEnemyTypes.generated.h"

/**
 * 护甲等级与穿甲等级共用同一套分级（需求方口径）：
 *   0 无甲 / 1 轻甲 / 2 中甲 / 3 重甲
 *
 * 对抗规则：
 *   护甲 > 穿甲 → 无法造成伤害（0%）
 *   护甲 = 穿甲 → 75% 伤害
 *   护甲 < 穿甲 → 全额伤害（100%）
 */
UENUM(BlueprintType)
enum class EArmorLevel : uint8
{
	None   UMETA(DisplayName = "无甲"),
	Light  UMETA(DisplayName = "轻甲"),
	Medium UMETA(DisplayName = "中甲"),
	Heavy  UMETA(DisplayName = "重甲")
};

/** 受击部位。倍率：头 2.0 / 躯干 1.0 / 其他 0.7 */
UENUM(BlueprintType)
enum class EHitPart : uint8
{
	Torso UMETA(DisplayName = "躯干"),
	Head  UMETA(DisplayName = "头部"),
	Limb  UMETA(DisplayName = "其他部位")
};

/** 怪物定位。决定刷怪点、行为树分支与武器配置 */
UENUM(BlueprintType)
enum class EEnemyRole : uint8
{
	Basic       UMETA(DisplayName = "基础型"),
	Ranged      UMETA(DisplayName = "远程型"),
	Support     UMETA(DisplayName = "支援型"),
	Scout       UMETA(DisplayName = "侦察型"),
	HeavyMelee  UMETA(DisplayName = "强力型·近战"),
	HeavyRanged UMETA(DisplayName = "强力型·远程")
};

/** 部位受击倍率：头 2.0 / 躯干 1.0 / 其他 0.7 */
WANGYI_API float GetHitPartMultiplier(EHitPart Part);

/** 护甲对抗系数：护甲>穿甲 → 0；相等 → 0.75；护甲<穿甲 → 1.0 */
WANGYI_API float GetArmorDamageScale(EArmorLevel Armor, EArmorLevel Penetration);

/**
 * 一次受击的最终伤害 = 基础伤害 × 护甲系数 × 部位倍率。
 * 护甲等级不够时直接返回 0（"无法击穿"）。
 */
WANGYI_API float ResolvePartDamage(float BaseDamage, EArmorLevel Penetration, EArmorLevel PartArmor, EHitPart Part);

/** 把等级转成中文名，供 HUD/日志用 */
WANGYI_API FText GetArmorLevelText(EArmorLevel Level);
