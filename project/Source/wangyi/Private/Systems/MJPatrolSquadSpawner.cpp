// 系统：刷怪 / 职责：巡逻队调度器——每隔一段时间挑一条"入口离玩家足够远"的路线，刷一队怪沿路线行进，走到出口就清掉 / 信号：OnSquadSpawned, OnSquadExited / 方法：SpawnSquad, UpdateSquads, CollectRoutes, PickRouteForPlayer / 依赖：AActor, AMJPatrolRoute, AEnemyCharacter, ASurvivalGameMode
// 挂载场景：关卡里放一个；若地图里已有 AMJPatrolRoute 但没放本 Actor，SurvivalGameMode 会自动补一个

#include "Systems/MJPatrolSquadSpawner.h"

#include "AI/EnemyCharacter.h"
#include "Characters/MJEnemy_Support.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/MJPatrolRoute.h"
#include "Kismet/GameplayStatics.h"

AMJPatrolSquadSpawner::AMJPatrolSquadSpawner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMJPatrolSquadSpawner::BeginPlay()
{
	Super::BeginPlay();

	CollectRoutes();
	SpawnCountdown = FMath::Max(0.f, FirstSpawnDelay);
}

void AMJPatrolSquadSpawner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 对局没在跑就不调度（文档：对局结束后停止生成）
	const ASurvivalGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
	if (Mode && !Mode->IsRunning())
	{
		return;
	}

	// 先清理已经走到出口的队员，腾出名额
	UpdateSquads();

	SpawnCountdown -= DeltaSeconds;
	if (SpawnCountdown > 0.f)
	{
		return;
	}

	SpawnCountdown = FMath::Max(1.f, SpawnInterval);

	if (Squads.Num() >= FMath::Max(1, MaxActiveSquads))
	{
		return;
	}

	SpawnSquad();
}

void AMJPatrolSquadSpawner::CollectRoutes()
{
	// 编辑器里配了就以配的为准，不自动收集，避免摆了一条不想用的也被刷
	if (Routes.Num() > 0 || !GetWorld())
	{
		return;
	}

	for (TActorIterator<AMJPatrolRoute> It(GetWorld()); It; ++It)
	{
		Routes.Add(*It);
	}
}

AMJPatrolRoute* AMJPatrolSquadSpawner::PickRouteForPlayer(const AActor* Player) const
{
	TArray<AMJPatrolRoute*> Candidates;

	for (AMJPatrolRoute* Route : Routes)
	{
		if (!Route)
		{
			continue;
		}

		// 约束 1：入口离玩家太近的路线直接排除，不允许贴脸刷新
		if (Player && FVector::Dist(Route->GetEntryLocation(), Player->GetActorLocation()) < MinSpawnDistanceFromPlayer)
		{
			continue;
		}

		// 约束 2：已经有一队在走的路线不再占用
		bool bInUse = false;
		for (const FMJPatrolSquad& Squad : Squads)
		{
			if (Squad.Route.Get() == Route)
			{
				bInUse = true;
				break;
			}
		}
		if (bInUse)
		{
			continue;
		}

		Candidates.Add(Route);
	}

	if (Candidates.Num() == 0)
	{
		return nullptr;
	}

	return Candidates[FMath::RandHelper(Candidates.Num())];
}

bool AMJPatrolSquadSpawner::SpawnSquad()
{
	UWorld* World = GetWorld();
	if (!World || !EnemyClass)
	{
		return false;
	}

	if (Routes.Num() == 0)
	{
		CollectRoutes();
	}
	if (Routes.Num() == 0)
	{
		return false;
	}

	// 找玩家：优先用本局玩家，退回 0 号本地玩家
	const ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>();
	const AActor* Player = Mode ? Cast<AActor>(Mode->GetRunPlayer()) : nullptr;
	if (!Player)
	{
		Player = UGameplayStatics::GetPlayerPawn(this, 0);
	}

	AMJPatrolRoute* Route = PickRouteForPlayer(Player);
	if (!Route)
	{
		return false;
	}

	// 队员在入口附近沿"横向"散开，面朝行进方向，看起来才像一支队伍
	const FVector Entry = Route->GetEntryLocation();
	const FRotator EntryRotation = Route->GetEntryRotation();
	const FVector Right = FRotationMatrix(EntryRotation).GetUnitAxis(EAxis::Y);

	FMJPatrolSquad Squad;
	Squad.Route = Route;
	Squad.Index = TotalSquadsSpawned;

	const int32 Low = FMath::Min(MinSquadSize, MaxSquadSize);
	const int32 High = FMath::Max(MinSquadSize, MaxSquadSize);
	const int32 Count = FMath::RandRange(FMath::Max(1, Low), FMath::Max(1, High));

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Offset = (Index - (Count - 1) * 0.5f) * SquadSpread;
		const FVector SpawnLocation = Entry + Right * Offset;

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

		AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(EnemyClass, SpawnLocation, EntryRotation, Params);
		if (!Enemy)
		{
			continue;
		}

		// 关键：先把路线挂上再起 AI，否则第一帧会按"随机游荡"跑偏
		Enemy->AssignPatrolRoute(Route);
		if (!Enemy->GetController())
		{
			Enemy->SpawnDefaultController();
		}

		Squad.Members.Add(Enemy);
	}

	// 支援型：固定刷在队尾（其他队员后方）。它跟着队伍走，但不参与攻击，
	// 价值在于"队伍减员或发现玩家时吹号"，把玩家位置共享出去。
	if (SupportClass)
	{
		const FVector Forward = FRotationMatrix(EntryRotation).GetUnitAxis(EAxis::X);
		const FVector TailLocation = Entry - Forward * SupportTailOffset;

		FActorSpawnParameters SupportParams;
		SupportParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

		AMJEnemy_Support* Support = World->SpawnActor<AMJEnemy_Support>(SupportClass, TailLocation, EntryRotation, SupportParams);
		if (Support)
		{
			Support->AssignPatrolRoute(Route);
			if (!Support->GetController())
			{
				Support->SpawnDefaultController();
			}
			Squad.Members.Add(Support);
		}
	}

	if (Squad.Members.Num() == 0)
	{
		return false;
	}

	++TotalSquadsSpawned;
	Squads.Add(Squad);
	OnSquadSpawned(Squad.Index, Entry);
	return true;
}

void AMJPatrolSquadSpawner::UpdateSquads()
{
	for (int32 SquadIndex = Squads.Num() - 1; SquadIndex >= 0; --SquadIndex)
	{
		FMJPatrolSquad& Squad = Squads[SquadIndex];
		AMJPatrolRoute* Route = Squad.Route.Get();

		for (int32 MemberIndex = Squad.Members.Num() - 1; MemberIndex >= 0; --MemberIndex)
		{
			AEnemyCharacter* Enemy = Squad.Members[MemberIndex].Get();

			// 死了或已经被销毁：直接出列
			if (!Enemy || Enemy->Health <= 0.f)
			{
				// 需求："巡逻队出现减员…吹响号角" —— 队伍一减员就通知队尾的支援型。
				// 支援型自己死掉不算减员触发（它已经没法吹号了）。
				if (Enemy && Enemy->Health <= 0.f && !Cast<AMJEnemy_Support>(Enemy))
				{
					NotifySquadCasualty(Squad);
				}
				Squad.Members.RemoveAt(MemberIndex);
				continue;
			}

			// 走到出口（路线没了也算走完，避免残留一堆没人管的怪）就清掉
			if (!Route || Route->IsAtOrPastExit(Enemy->GetActorLocation()))
			{
				Enemy->Destroy();
				Squad.Members.RemoveAt(MemberIndex);
			}
		}

		if (Squad.Members.Num() == 0)
		{
			OnSquadExited(Squad.Index);
			Squads.RemoveAt(SquadIndex);
		}
	}
}

void AMJPatrolSquadSpawner::NotifySquadCasualty(FMJPatrolSquad& Squad)
{
	// 找队尾的支援型让它吹号。RequestHorn 自带冷却，所以同一队反复减员也不会刷屏。
	for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
	{
		if (AMJEnemy_Support* Support = Cast<AMJEnemy_Support>(Member.Get()))
		{
			Support->RequestHorn();
			return;
		}
	}
}
