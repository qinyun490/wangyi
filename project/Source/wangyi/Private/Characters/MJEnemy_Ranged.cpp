// 系统：AI / 职责：远程型怪物实现 / 信号：无 / 方法：构造函数设默认数值 / 依赖：AMJEnemyBase
// 挂载场景：由巡逻队 / 资源点驻军刷出

#include "Characters/MJEnemy_Ranged.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_Shooting.h"

AMJEnemy_Ranged::AMJEnemy_Ranged()
{
	// 默认资产：模型/动画（B01 太阳守卫）＋ DA_Enemy_Ranged / DA_AI_Ranged
	LoadTypeDefaults(TEXT("Ranged"), TEXT("B01"), TEXT("SunLance"), TEXT("SolarSweep"));
	// 零资产兜底：远程型拿弩（数据资产里配了就以资产为准）
	if (!WeaponClass) WeaponClass = AWeapon_Shooting::StaticClass();

	// 远程型：血量低、视力很远、听力差、拿弩
	MaxHealth = 55.f;
	Health = MaxHealth;
	GoldReward = 10;

	// 感知：视力很远、听力差
	SightRadius = 1800.f;
	HearingRadius = 300.f;

	// 远程：拉开距离打，别贴上来
	AttackRange = 1200.f;

	// 近战（2026-12-02）：远程型不是"不会近战"，而是"被贴脸时只能拿枪托砸一下"——
	// 距离比基础型的 200 更短，保证它的主要手段仍然是远程，近战只是兜底。
	MeleeRange = 150.f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 380.f;
	}
}

void AMJEnemy_Ranged::TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted)
{
	Super::TickEnemyBehavior(DeltaSeconds, bJustSpotted);

	// 需求："发现玩家后会立刻发射一发箭矢然后开始装填射击"
	// 做法是让这一发无视射速冷却；之后的节奏照旧由武器的装填/射速控制。
	if (bJustSpotted && bFireFirstShotImmediately)
	{
		if (AWeapon_Base* Weapon = GetCurrentWeapon())
		{
			Weapon->ReadyNextShotImmediately();
		}
	}
}
