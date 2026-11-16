// 系统：AI / 职责：强力型怪物实现——重甲、慢速、同步仇恨 / 信号：无 / 方法：构造函数设默认数值, OnAllySpottedPlayer / 依赖：AMJEnemyBase
// 挂载场景：资源点营地与巡逻队少量刷出

#include "Characters/MJEnemy_Heavy.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/MJEnemyIntelSubsystem.h"
#include "Weapons/Weapon_Melee.h"

AMJEnemy_Heavy::AMJEnemy_Heavy()
{
	// 默认资产：模型/动画（B02 深渊守望者）＋ DA_Enemy_Heavy / DA_AI_Heavy
	LoadTypeDefaults(TEXT("Heavy"), TEXT("B02"), TEXT("HammerFist"), TEXT("QuakeStomp"));
	// 零资产兜底：强力型拿长剑近战（远程变体想要巨弩的话，在数据资产里配 WeaponClass）
	if (!WeaponClass) WeaponClass = AWeapon_Melee::StaticClass();

	// 强力型：血厚、移速慢、视听极差
	MaxHealth = 400.f;
	Health = MaxHealth;
	GoldReward = 45;

	// 各部位护甲不同——这是"精准打击弱点绕开护甲"的落点：
	// 躯干重甲(3)：低穿甲武器(弓=1)完全打不动
	// 头部轻甲(1)：弓刚好够，且头部倍率 2.0
	HeadArmor = EArmorLevel::Light;
	TorsoArmor = EArmorLevel::Heavy;
	LimbArmor = EArmorLevel::Medium;

	// 感知：视力与听力都极差——所以它只能靠同伴发现玩家后同步仇恨才动
	SightRadius = 300.f;
	HearingRadius = 200.f;

	// 攻击距离随变体走：近战型贴脸挥砍、远程型远远地射巨弩
	AttackRange = bMeleeVariant ? 200.f : 1500.f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 220.f;
	}
}

void AMJEnemy_Heavy::OnAllySpottedPlayer(AActor* Player, const FVector& PlayerLocation)
{
	if (!Player)
	{
		return;
	}

	// 同步仇恨：半径内的同伴一起进入战斗（强力型自己视听极差，全靠这一步才动）
	if (UWorld* World = GetWorld())
	{
		if (UMJEnemyIntelSubsystem* Intel = World->GetSubsystem<UMJEnemyIntelSubsystem>())
		{
			Intel->SyncAggro(this, Player, AggroShareRadius);
		}
	}

	// 自己也进战斗
	CurrentEnemy = Player;
	LastLocation = PlayerLocation;
	bHasLastLocation = true;
}

float AMJEnemy_Heavy::GetVariantDamageMultiplier() const
{
	// 需求："近战型拿着长剑，会使用挥砍造成巨量伤害；远程型拿着巨弩，会发射造成巨量伤害的弩箭"
	return bMeleeVariant ? MeleeDamageMultiplier : RangedDamageMultiplier;
}
