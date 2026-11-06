// 系统：刷怪 / 职责：资源点实现——奖励只发一次、驻军按配置刷并在上限内补刷 / 信号：OnGarrisonSpawned, OnRewardClaimed / 方法：ClaimReward, SpawnGarrison / 依赖：AActor, AMJEnemyBase, AMJPatrolRoute
// 挂载场景：地图上金币较多的地方摆一个

#include "Gameplay/MJResourcePoint.h"

#include "Characters/MJEnemyBase.h"
#include "Components/BillboardComponent.h"
#include "Engine/World.h"
#include "Gameplay/MJPatrolRoute.h"

AMJResourcePoint::AMJResourcePoint()
{
	PrimaryActorTick.bCanEverTick = true;

	// 只给个可视化锚点，方便在关卡里看到资源点位置；不依赖任何美术资产
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	UBillboardComponent* Marker = CreateDefaultSubobject<UBillboardComponent>(TEXT("Marker"));
	Marker->SetupAttachment(Root);
}

void AMJResourcePoint::BeginPlay()
{
	Super::BeginPlay();
	SpawnGarrison();
}

void AMJResourcePoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bRespawnGarrison || Garrison.Num() == 0)
	{
		return;
	}

	// 打光了才补刷：这样玩家清完营地能有一段安全搜刮窗口
	if (GetGarrisonAliveCount() > 0)
	{
		RespawnTimer = 0.f;
		return;
	}

	RespawnTimer += DeltaSeconds;
	if (RespawnTimer >= RespawnInterval)
	{
		RespawnTimer = 0.f;
		SpawnGarrison();
	}
}

int32 AMJResourcePoint::GetGarrisonAliveCount() const
{
	int32 Alive = 0;
	for (const TWeakObjectPtr<AMJEnemyBase>& Member : GarrisonMembers)
	{
		if (Member.IsValid() && Member->Health > 0.f)
		{
			++Alive;
		}
	}
	return Alive;
}

int32 AMJResourcePoint::SpawnGarrison()
{
	UWorld* World = GetWorld();
	if (!World || Garrison.Num() == 0)
	{
		return 0;
	}

	// 清掉已经失效或已经打死的引用，再按剩余名额刷。
	// 注意必须连"死了但还没销毁"的一起清掉——否则死怪会一直占着 MaxAlive 的名额，
	// 补刷永远刷不出来。
	GarrisonMembers.RemoveAll([](const TWeakObjectPtr<AMJEnemyBase>& Member)
	{
		return !Member.IsValid() || Member->Health <= 0.f;
	});

	int32 Budget = FMath::Max(0, MaxAlive - GarrisonMembers.Num());
	int32 Spawned = 0;

	for (const FMJGarrisonEntry& Entry : Garrison)
	{
		if (Budget <= 0)
		{
			break;
		}
		if (!Entry.EnemyClass)
		{
			continue;
		}

		const int32 Count = FMath::Min(Entry.Count, Budget);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// 在半径内随机取一个落点
			const float Angle = FMath::FRandRange(0.f, 2.f * PI);
			const float Distance = FMath::Sqrt(FMath::FRand()) * SpawnRadius;
			const FVector Offset(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
			const FVector SpawnLocation = GetActorLocation() + Offset;

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

			AMJEnemyBase* Enemy = World->SpawnActor<AMJEnemyBase>(Entry.EnemyClass, SpawnLocation, GetActorRotation(), Params);
			if (!Enemy)
			{
				continue;
			}

			// 营地路线（可选）：侦察型这类要沿路径巡逻的，先把路线挂上再起 AI
			if (PatrolRoute)
			{
				Enemy->AssignPatrolRoute(PatrolRoute);
			}

			if (!Enemy->GetController())
			{
				Enemy->SpawnDefaultController();
			}

			GarrisonMembers.Add(Enemy);
			++Spawned;
			--Budget;
		}
	}

	if (Spawned > 0)
	{
		OnGarrisonSpawned(Spawned);
	}
	return Spawned;
}

int32 AMJResourcePoint::ClaimReward(AActor* Claimer)
{
	// 只发一次：已领过就返回 0
	if (bRewardClaimed || !Claimer)
	{
		return 0;
	}

	bRewardClaimed = true;
	OnRewardClaimed(Claimer, GoldReward);
	return GoldReward;
}
