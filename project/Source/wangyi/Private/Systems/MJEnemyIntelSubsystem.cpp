// 系统：AI / 职责：怪物情报广播实现 / 信号：无 / 方法：SharePlayerPosition, LureToLocation, SyncAggro / 依赖：UWorldSubsystem, AEnemyCharacter
// 挂载场景：世界子系统，无需摆放

#include "Systems/MJEnemyIntelSubsystem.h"

#include "AI/EnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UMJEnemyIntelSubsystem::GatherMonstersInRadius(const FVector& Origin, float Radius, AActor* Source, TArray<AEnemyCharacter*>& Out) const
{
	UWorld* World = GetWorld();
	if (!World || Radius <= 0.f)
	{
		return;
	}

	const float RadiusSq = FMath::Square(Radius);

	for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
	{
		AEnemyCharacter* Monster = *It;
		if (!Monster || Monster == Source)
		{
			continue;
		}

		// 死了的怪不该被情报唤醒
		if (Monster->Health <= 0.f)
		{
			continue;
		}

		if (FVector::DistSquared(Monster->GetActorLocation(), Origin) <= RadiusSq)
		{
			Out.Add(Monster);
		}
	}
}

int32 UMJEnemyIntelSubsystem::SharePlayerPosition(AActor* Source, AActor* Player, const FVector& PlayerLocation, float Radius)
{
	if (!Player)
	{
		return 0;
	}

	TArray<AEnemyCharacter*> Monsters;
	GatherMonstersInRadius(PlayerLocation, Radius, Source, Monsters);

	int32 Affected = 0;
	for (AEnemyCharacter* Monster : Monsters)
	{
		// 直接锁定玩家：它们会立刻走战斗分支追过来。
		// 这里不做视线检查——号角穿墙，这是需求明确的口径。
		Monster->CurrentEnemy = Player;
		Monster->LastLocation = PlayerLocation;
		Monster->bHasLastLocation = true;
		++Affected;
	}
	return Affected;
}

int32 UMJEnemyIntelSubsystem::LureToLocation(AActor* Source, const FVector& Location, float Radius)
{
	TArray<AEnemyCharacter*> Monsters;
	GatherMonstersInRadius(Location, Radius, Source, Monsters);

	int32 Affected = 0;
	for (AEnemyCharacter* Monster : Monsters)
	{
		// 只给"最后已知位置"，不给仇恨：怪是去查看那个点，而不是隔着墙锁定玩家。
		// 已经锁定玩家的怪保持原状，不被信号箭打断。
		if (!Monster->CurrentEnemy.IsValid())
		{
			Monster->LastLocation = Location;
			Monster->bHasLastLocation = true;
		}
		++Affected;
	}
	return Affected;
}

int32 UMJEnemyIntelSubsystem::SyncAggro(AActor* Source, AActor* Player, float Radius)
{
	if (!Player)
	{
		return 0;
	}

	TArray<AEnemyCharacter*> Monsters;
	GatherMonstersInRadius(Source ? Source->GetActorLocation() : Player->GetActorLocation(), Radius, Source, Monsters);

	int32 Affected = 0;
	for (AEnemyCharacter* Monster : Monsters)
	{
		Monster->CurrentEnemy = Player;
		Monster->LastLocation = Player->GetActorLocation();
		Monster->bHasLastLocation = true;
		++Affected;
	}
	return Affected;
}
