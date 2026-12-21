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

	if (UAnimSequence* First = LoadAnim(AttackA))
	{
		AttackAnimations.Add(First);
	}
	if (AttackB)
	{
		if (UAnimSequence* Second = LoadAnim(AttackB))
		{
			AttackAnimations.Add(Second);
		}
	}
}

void AMJEnemyBase::ApplyTypeLoadout()
{
	// ==== 型别装备（L0 2026-12-16：远程型用弩，其余四型用近战；不改 Content 二进制资产）====
	if (TypeRole == EEnemyRole::Ranged)
	{
		// 远程型：弩（AWeapon_Shooting 链路 + 运行时弩数据 + SM_探路手弩 视觉）
		WeaponClass = AWeapon_Crossbow::StaticClass();
		// 被贴脸时的近战兜底：范围/伤害若被配成 0 给合理默认，但主要手段仍是弩
		if (MeleeRange <= 0.f) MeleeRange = 150.f;
		if (MeleeDamage <= 0.f) MeleeDamage = 15.f;
		if (MeleeWindup < 0.f) MeleeWindup = 0.25f;
		if (MeleeInterval <= 0.f) MeleeInterval = 1.2f;
		return;
	}

	// 其余四型（Basic / Scout / Support / Heavy）：只走近战，武器槽放近战武器（不走开火分支）
	WeaponClass = AWeapon_Melee::StaticClass();
	if (MeleeRange <= 0.f) MeleeRange = 180.f;       // 支援型以前是 0（不攻击），本需求要求它也能近战
	if (MeleeDamage <= 0.f) MeleeDamage = 20.f;
	if (MeleeWindup < 0.f) MeleeWindup = 0.3f;
	if (MeleeInterval <= 0.f) MeleeInterval = 1.2f;

	// 追击必须停在近战够得着的距离：数据资产里的远程 AttackRange（如侦察型 900）不能把近战怪停在远处
	const float DesiredStop = FMath::Max(50.f, MeleeRange - 20.f);
	AttackRange = (AttackRange > 0.f) ? FMath::Min(AttackRange, DesiredStop) : DesiredStop;
}
