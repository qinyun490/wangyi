// 系统：AI / 职责：强力型怪物实现——重甲、慢速、同步仇恨 / 信号：无 / 方法：构造函数设默认数值, OnAllySpottedPlayer / 依赖：AMJEnemyBase
// 挂载场景：资源点营地与巡逻队少量刷出

#include "Characters/MJEnemy_Heavy.h"

#include "GameFramework/CharacterMovementComponent.h"

AMJEnemy_Heavy::AMJEnemy_Heavy()
{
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

	// 同步仇恨：直接把这名玩家记为当前目标，并记下位置供警戒分支用
	CurrentEnemy = Player;
	LastLocation = PlayerLocation;
	bHasLastLocation = true;
}
