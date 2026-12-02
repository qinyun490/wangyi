// 系统：数据 / 职责：怪物类型体系的公共枚举与伤害结算规则——受击部位倍率与伤害解析 / 信号：无 / 方法：GetHitPartMultiplier, ResolvePartDamage / 依赖：无（纯类型与纯函数）
// 挂载场景：被 UEnemyData / AMJEnemyBase 共同引用
#pragma once

#include "CoreMinimal.h"
#include "MJEnemyTypes.generated.h"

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

/**
 * 一次受击的最终伤害 = 基础伤害 × 部位倍率。
 * 非正伤害直接返回 0；没有护甲/穿甲分级，也就不存在"打不穿"的分支。
 */
WANGYI_API float ResolvePartDamage(float BaseDamage, EHitPart Part);
