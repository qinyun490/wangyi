// 系统：AI / 职责：支援型怪物实现——延迟吹号、穿墙共享玩家位置 / 信号：OnHornSounded / 方法：RequestHorn, Tick / 依赖：AMJEnemyBase, AMJEnemyBase
// 挂载场景：由巡逻队刷出（固定队尾）

#include "Characters/MJEnemy_Support.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Systems/MJEnemyIntelSubsystem.h"

AMJEnemy_Support::AMJEnemy_Support()
{
	// 默认资产：模型/动画（H01 无冕之王）＋ DA_Enemy_Support / DA_AI_Support
	LoadTypeDefaults(TEXT("Support"), TEXT("H01"), TEXT("RoyalCleave"), TEXT("VaultSalvo"));
	// 支援型不持有武器：需求口径是"队尾吹号、不主动攻击"，所以这里故意不设 WeaponClass

	// 支援型：血量低、不能攻击、视力与听力都强
	MaxHealth = 50.f;
	Health = MaxHealth;
	GoldReward = 15;

	// 感知：视力与听力都很强——它得先看见玩家，号角才共享得出位置
	SightRadius = 2000.f;
	HearingRadius = 1600.f;

	// 无主动攻击能力：伤害走数据资产（EnemyData->AttackDamage = 0），角色本身不持有该字段
	// 近战（2026-12-02）：支援型按需求口径"不主动攻击"，所以 MeleeRange = 0 → CanMelee 恒为 false。
	// 写出来而不是靠基类默认值，是为了让人一眼看出"这一型是故意不近战的"。
	MeleeRange = 0.f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = 400.f;
	}
}

bool AMJEnemy_Support::RequestHorn()
{
	if (bHornSounded && HornCooldownTimer > 0.f)
	{
		return false;
	}

	// 记下这次吹号的起手时间，真正吹响在 Tick 里延迟 HornDelay 秒
	HornTimer = HornDelay;
	return true;
}

void AMJEnemy_Support::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (HornCooldownTimer > 0.f)
	{
		HornCooldownTimer = FMath::Max(0.f, HornCooldownTimer - DeltaTime);
	}

	if (HornTimer <= 0.f)
	{
		return;
	}

	HornTimer -= DeltaTime;
	if (HornTimer > 0.f)
	{
		return;
	}

	// 吹响：标记 + 下发情报 + 交给蓝图表现
	bHornSounded = true;
	HornCooldownTimer = HornCooldown;

	// 需求口径：号角穿墙共享玩家位置，但前提是支援型自己已经掌握玩家位置。
	// 没看见玩家的话，号角只是响了，其他怪拿不到任何位置信息。
	if (AActor* Player = CurrentEnemy.Get())
	{
		if (UWorld* World = GetWorld())
		{
			if (UMJEnemyIntelSubsystem* Intel = World->GetSubsystem<UMJEnemyIntelSubsystem>())
			{
				Intel->SharePlayerPosition(this, Player, Player->GetActorLocation(), HornRadius);
			}
		}
	}

	OnHornSounded();
}

void AMJEnemy_Support::Died()
{
	// 需求："如果号角吹响后支援型怪死亡，则其他怪会向着最后发现玩家所在位置移动/射击"
	// 只播"地点"、不给仇恨：其他怪是去那个点查，而不是隔着墙一直锁定玩家。
	// 没吹过号就死了的话，其他怪本来也没拿到位置，不用播。
	if (bHornSounded && bHasLastLocation)
	{
		if (UWorld* World = GetWorld())
		{
			if (UMJEnemyIntelSubsystem* Intel = World->GetSubsystem<UMJEnemyIntelSubsystem>())
			{
				Intel->LureToLocation(this, LastLocation, HornRadius);
			}
		}
	}

	Super::Died();
}
