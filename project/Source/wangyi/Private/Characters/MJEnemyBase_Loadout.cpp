// 系统：AI / 职责：怪物型别默认资产与型别装备策略（LoadTypeDefaults：模型/动画/数据资产；ApplyTypeLoadout：远程型=弩、其余四型=近战） / 信号：无 / 方法：LoadTypeDefaults, ApplyTypeLoadout / 依赖：AMJEnemyBase, UEnemyData, UAIDataAsset, AWeapon_Crossbow, AWeapon_Melee
// 挂载场景：由五个 MJEnemy_* 子类构造函数调用 LoadTypeDefaults；AMJEnemyBase::BeginPlay 调用 ApplyTypeLoadout（从 MJEnemyBase.cpp 拆出，L0 2026-12-16）

#include "Characters/MJEnemyBase.h"

#include "AI/AIDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Data/UEnemyData.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/Weapon_Crossbow.h"
#include "Weapons/Weapon_Melee.h"


void AMJEnemyBase::LoadTypeDefaults(const TCHAR* Type, const TCHAR* MonsterFolder, const TCHAR* AttackA, const TCHAR* AttackB)
{
	// 记下本型定位（不依赖数据资产存在）：远程型=弩，其余四型=近战
	if (FCString::Stricmp(Type, TEXT("Ranged")) == 0)       TypeRole = EEnemyRole::Ranged;
	else if (FCString::Stricmp(Type, TEXT("Scout")) == 0)   TypeRole = EEnemyRole::Scout;
	else if (FCString::Stricmp(Type, TEXT("Support")) == 0) TypeRole = EEnemyRole::Support;
	else if (FCString::Stricmp(Type, TEXT("Heavy")) == 0)   TypeRole = EEnemyRole::HeavyMelee;
	else                                                    TypeRole = EEnemyRole::Basic;

	// 守卫同款战斗风格（L0 2026-12-26）：TypeRole → ERuinsCombatStyle + 五个守卫 BP 的数值。
	// 必须在构造期就落好（CDO 也带着守卫数值），BeginPlay 的 ApplyTypeLoadout 再按它算交战距离。
	ApplyCombatStyleDefaults();

	// ---- 数值资产与 AI 参数（由 MJCreateEnemyData 命令let 生成；不在则留空，照旧跑构造函数里的默认值）----
	{
		const FString DataPath = FString::Printf(TEXT("/Game/Data/DA_Enemy_%s.DA_Enemy_%s"), Type, Type);
		ConstructorHelpers::FObjectFinder<UEnemyData> Finder(*DataPath);
		if (Finder.Succeeded())
		{
			EnemyData = Finder.Object;
		}
	}
	{
		const FString AIPath = FString::Printf(TEXT("/Game/Data/DA_AI_%s.DA_AI_%s"), Type, Type);
		ConstructorHelpers::FObjectFinder<UAIDataAsset> Finder(*AIPath);
		if (Finder.Succeeded())
		{
			AICharacterAsset = Finder.Object;
		}
	}

	// ---- 模型与动画：/Game/Monsters/Ruins/<MonsterFolder>/ ----
	const FString Root = FString::Printf(TEXT("/Game/Monsters/Ruins/%s/"), MonsterFolder);
	{
		const FString MeshPath = FString::Printf(TEXT("%sSK_%s.SK_%s"), *Root, MonsterFolder, MonsterFolder);
		ConstructorHelpers::FObjectFinder<USkeletalMesh> Finder(*MeshPath);
		if (Finder.Succeeded())
		{
			MonsterMesh = Finder.Object;
		}
	}

	// 动画命名规则：A_<MonsterFolder>_<动作>
	auto LoadAnim = [&Root, MonsterFolder](const TCHAR* Action) -> UAnimSequence*
	{
		const FString Path = FString::Printf(TEXT("%sAnimations/A_%s_%s.A_%s_%s"),
			*Root, MonsterFolder, Action, MonsterFolder, Action);
		ConstructorHelpers::FObjectFinder<UAnimSequence> Finder(*Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
	};

	WalkAnimation = LoadAnim(TEXT("Walk"));
	DeathAnimation = LoadAnim(TEXT("Death"));

	// 守卫 BP 的两段攻击动画就是这套命名：AttackA=普通攻击（AttackAnimation），AttackB=特殊技（SpecialAnimation）。
	// 苔石守卫/幽蓝墓卫在守卫 BP 里也没有 SpecialAnimation，所以 Basic/Scout 只传一个动作名，不补特殊技。
	AttackAnimation = LoadAnim(AttackA);
	if (AttackAnimation)
	{
		AttackAnimations.Add(AttackAnimation);
	}
	SpecialAnimation = AttackB ? LoadAnim(AttackB) : nullptr;
	if (SpecialAnimation)
	{
		AttackAnimations.Add(SpecialAnimation);
	}
}

void AMJEnemyBase::ApplyTypeLoadout()
{
	// ==== 型别装备（L0 2026-12-16；2026-12-26 攻击改为守卫同款风格）====
	// 武器只保留"外观/握持"语义：Ranged（Sentinel）仍挂弩视觉（AWeapon_Crossbow），
	// 但 BTTaskNode_Fire 对 AMJEnemyBase 一律走守卫风格打击，不再调用弩的 Fire/换弹（不留两套射击逻辑）。
	if (TypeRole == EEnemyRole::Ranged)
	{
		WeaponClass = AWeapon_Crossbow::StaticClass();
	}
	else
	{
		WeaponClass = AWeapon_Melee::StaticClass();
	}

	// 交战停步距离对齐守卫行为树的 ApproachRadius：GetStrikeRange() * 0.85。
	// 数据资产里的 AttackRange 只能把它再拉近，不能把 Caster/King/Sentinel 拉到近战距离去。
	const float StyleStop = FMath::Max(50.f, GetStrikeRange() * .85f);
	AttackRange = (AttackRange > 0.f) ? FMath::Min(AttackRange, StyleStop) : StyleStop;
}
