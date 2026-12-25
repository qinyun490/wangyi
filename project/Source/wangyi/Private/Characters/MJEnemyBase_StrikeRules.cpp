// 系统：战斗·AI / 职责：巡逻队五型怪的守卫同款战斗规则纯函数（风格映射、数值默认、特殊技/施法/命中时刻/蓄力灯颜色），不碰世界、可直接单测 / 信号：无 / 方法：CombatStyleForRole, GetCombatStyleDefaults, IsHybridStyle, ShouldUseSpecial, ShouldCastStrike, GetStrikeRangeFor, PickStrikeImpactRange, BuildStrikeImpactTimes, GetCastLightColor, ApplyCombatStyleDefaults / 依赖：AMJEnemyBase, ERuinsCombatStyle（AI/RuinsPatrolGuard.h）
// 挂载场景：LoadTypeDefaults 调用 ApplyCombatStyleDefaults；MJEnemyBase_Strike.cpp 的 BeginStrike/ResolveStrike 与测试读这些规则。
// 数值依据（2026-12-26 从 Content 里五个守卫 BP 的导出数据逐项读出，再与守卫 C++ 默认值对齐）：
//   Stone    BP_苔石守卫：MeleeRange=170 AttackWindup=0.5；其余用守卫 C++ 默认（MeleeDamage=12 AttackInterval=1.5 CastRange=1000）
//   Caster   BP_幽蓝墓卫：AttackWindup=0.733333(22/30)；其余默认（MeleeDamage=12 MeleeRange=150 CastRange=1000）
//   Sentinel BP_日轮圣卫：CastRange=1200 MeleeDamage=21 MeleeRange=270 AttackWindup=0.733333(22/30)
//   Warden   BP_深庭典狱长：MeleeDamage=27 MeleeRange=245 AttackWindup=1.133333(34/30)；CastRange 默认 1000
//   King     BP_无冕之王：CastRange=1200 MeleeDamage=30 MeleeRange=240 AttackWindup=0.533333(16/30)
//   KeepDistance/LaserRadius/LaserDuration/AttackInterval 守卫 BP 未覆盖，统一用守卫 C++ 默认 420/13/0.32/1.5。

#include "Characters/MJEnemyBase.h"

ERuinsCombatStyle AMJEnemyBase::CombatStyleForRole(EEnemyRole Role)
{
	// 模型/原型一一对应（与 Content/Monsters/Ruins/<M> 及守卫 BP 的 CombatStyle 覆盖一致）
	switch (Role)
	{
	case EEnemyRole::Scout:      return ERuinsCombatStyle::Caster;     // M02 幽蓝墓卫
	case EEnemyRole::Ranged:     return ERuinsCombatStyle::Sentinel;   // B01 日轮圣卫
	case EEnemyRole::HeavyMelee:
	case EEnemyRole::HeavyRanged:return ERuinsCombatStyle::Warden;     // B02 深庭典狱长
	case EEnemyRole::Support:    return ERuinsCombatStyle::King;       // H01 无冕之王
	case EEnemyRole::Basic:
	default:                     return ERuinsCombatStyle::Stone;      // M01 苔石守卫
	}
}

void AMJEnemyBase::GetCombatStyleDefaults(ERuinsCombatStyle Style, float& OutMeleeDamage, float& OutMeleeRange,
	float& OutAttackWindup, float& OutCastRange, float& OutAttackInterval, float& OutKeepDistance)
{
	// 先落守卫 C++ 默认值（ARuinsPatrolGuard.h 的属性初始化），再按 BP 覆盖逐项替换
	OutMeleeDamage = 12.f;
	OutMeleeRange = 150.f;
	OutAttackWindup = .45f;
	OutCastRange = 1000.f;
	OutAttackInterval = 1.5f;
	OutKeepDistance = 420.f;
	switch (Style)
	{
	case ERuinsCombatStyle::Stone:
		OutMeleeRange = 170.f;
		OutAttackWindup = .5f;
		break;
	case ERuinsCombatStyle::Caster:
		OutAttackWindup = 22.f / 30.f;
		break;
	case ERuinsCombatStyle::Sentinel:
		OutMeleeDamage = 21.f;
		OutMeleeRange = 270.f;
		OutAttackWindup = 22.f / 30.f;
		OutCastRange = 1200.f;
		break;
	case ERuinsCombatStyle::Warden:
		OutMeleeDamage = 27.f;
		OutMeleeRange = 245.f;
		OutAttackWindup = 34.f / 30.f;
		break;
	case ERuinsCombatStyle::King:
		OutMeleeDamage = 30.f;
		OutMeleeRange = 240.f;
		OutAttackWindup = 16.f / 30.f;
		OutCastRange = 1200.f;
		break;
	}
}

void AMJEnemyBase::ApplyCombatStyleDefaults()
{
	// 由 LoadTypeDefaults 在记下 TypeRole 之后调用（子类构造函数里），所以 CDO 也直接带守卫数值
	CombatStyle = CombatStyleForRole(TypeRole);
	float Damage = 0.f, Range = 0.f, Windup = 0.f, Cast = 0.f, Interval = 0.f, Keep = 0.f;
	GetCombatStyleDefaults(CombatStyle, Damage, Range, Windup, Cast, Interval, Keep);
	MeleeDamage = Damage;
	MeleeRange = Range;
	MeleeWindup = Windup;
	MeleeInterval = Interval;
	CastRange = Cast;
	KeepDistance = Keep;
	LaserRadius = 13.f;
	LaserDuration = .32f;
}

bool AMJEnemyBase::IsHybridStyle(ERuinsCombatStyle Style)
{
	// 守卫：Hybrid = Sentinel || King（近战/施法按距离与第 3 次攻击切换）
	return Style == ERuinsCombatStyle::Sentinel || Style == ERuinsCombatStyle::King;
}

bool AMJEnemyBase::ShouldUseSpecial(ERuinsCombatStyle Style, bool bHasSpecialAnim, float Distance, float MeleeRange, int32 AttackNumber)
{
	// 逐行对齐 ARuinsPatrolGuard::BeginStrike:
	//   bSpecial = SpecialAnimation && ((Hybrid && GetDistanceTo(Player) > MeleeRange) || AttackNumber % 3 == 0)
	return bHasSpecialAnim && ((IsHybridStyle(Style) && Distance > MeleeRange) || AttackNumber % 3 == 0);
}

bool AMJEnemyBase::ShouldCastStrike(ERuinsCombatStyle Style, bool bSpecial)
{
	// 逐行对齐：bCasting = CombatStyle == Caster || (Hybrid && bSpecial)
	return Style == ERuinsCombatStyle::Caster || (IsHybridStyle(Style) && bSpecial);
}

float AMJEnemyBase::GetStrikeRangeFor(ERuinsCombatStyle Style, bool bHasSpecialAnim, float InCastRange, float InMeleeRange)
{
	// 逐行对齐 ARuinsPatrolGuard::GetStrikeRange:
	//   Caster || (Hybrid && SpecialAnimation) ? CastRange : MeleeRange
	return (Style == ERuinsCombatStyle::Caster || (IsHybridStyle(Style) && bHasSpecialAnim)) ? InCastRange : InMeleeRange;
}

float AMJEnemyBase::PickStrikeImpactRange(ERuinsCombatStyle Style, bool bSpecial, float InCastRange, float InMeleeRange)
{
	// 逐行对齐 BeginStrike: ImpactRange = bCasting ? CastRange : MeleeRange
	return ShouldCastStrike(Style, bSpecial) ? InCastRange : InMeleeRange;
}

TArray<float> AMJEnemyBase::BuildStrikeImpactTimes(ERuinsCombatStyle Style, bool bSpecial, bool bAnimPresent,
	float RecoveryEnd, float AttackWindup)
{
	// 逐行对齐 ARuinsPatrolGuard::BeginStrike 的 ImpactTimes 段（bSpecial = 本次是否走特殊技）
	TArray<float> Times;
	Times.Add(FMath::Min(RecoveryEnd, FMath::Max(.1f, AttackWindup)));
	if (Style == ERuinsCombatStyle::King && !bSpecial && bAnimPresent)
	{
		Times = { RecoveryEnd * 16.f / 72.f, RecoveryEnd * 29.f / 72.f, RecoveryEnd * 47.f / 72.f };
	}
	if (Style == ERuinsCombatStyle::Warden && bSpecial)
	{
		Times = { FMath::Min(RecoveryEnd, 44.f / 30.f) };
	}
	if (Style == ERuinsCombatStyle::King && bSpecial && bAnimPresent)
	{
		Times = { RecoveryEnd * 41.f / 106.f, RecoveryEnd * 57.f / 106.f, RecoveryEnd * 77.f / 106.f };
	}
	if (Style == ERuinsCombatStyle::Sentinel && bSpecial && bAnimPresent)
	{
		Times = { RecoveryEnd * 48.f / 83.f };
	}
	return Times;
}

FLinearColor AMJEnemyBase::GetCastLightColor(ERuinsCombatStyle Style)
{
	// 逐行对齐 ARuinsPatrolGuard::BeginStrike / OnRep_AttackPlayback 的 CastLight 配色
	return Style == ERuinsCombatStyle::Caster ? FLinearColor(.05f, .65f, 1.f) :
		Style == ERuinsCombatStyle::King ? FLinearColor(.65f, .12f, 1.f) : FLinearColor(1.f, .6f, .05f);
}
