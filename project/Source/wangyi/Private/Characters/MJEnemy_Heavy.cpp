// 系统：AI / 职责：强力型怪物实现——血厚、慢速、同步仇恨 / 信号：无 / 方法：构造函数设默认数值, OnAllySpottedPlayer / 依赖：AMJEnemyBase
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

	// 感知：视力与听力都极差——所以它只能靠同伴发现玩家后同步仇恨才动
	SightRadius = 300.f;
	HearingRadius = 200.f;

	// 交战距离（2026-12-26 守卫 Warden 档）：不再按"远程变体"拉开，一律 245*0.85；
	// bMeleeVariant 现在只决定伤害倍率（历史变体保留）
	AttackRange = 208.f;

	// 移速走统一入口（内含上限夹紧）
	ApplyWalkSpeed(220.f);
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
