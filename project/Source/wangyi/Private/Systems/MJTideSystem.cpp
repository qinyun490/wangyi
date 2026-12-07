#include "Systems/MJTideSystem.h"

#include "AI/EnemyCharacter.h"
#include "Characters/MJEnemyBase.h"   // 移速统一入口（ApplyWalkSpeed，含上限夹紧）
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

AMJTideSystem::AMJTideSystem()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMJTideSystem::UpdateTide(float DeltaSeconds, float ElapsedTime)
{
	if (StageConfigs.Num() == 0)
	{
		return;
	}

	// 取最后一个已到点的阶段
	int32 NewIndex = 0;
	for (int32 Index = 0; Index < StageConfigs.Num(); ++Index)
	{
		if (ElapsedTime >= StageConfigs[Index].StartTime)
		{
			NewIndex = Index;
		}
	}

	if (NewIndex != CurrentStageIndex)
	{
		CurrentStageIndex = NewIndex;
		OnStageChanged.Broadcast();
	}
}

FTideStageConfig AMJTideSystem::GetCurrentStageConfig() const
{
	if (StageConfigs.IsValidIndex(CurrentStageIndex))
	{
		return StageConfigs[CurrentStageIndex];
	}
	return FTideStageConfig();
}

void AMJTideSystem::SpawnWave()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FTideStageConfig Stage = GetCurrentStageConfig();
	if (!Stage.EnemyClass)
	{
		return;
	}

	// 存活数同时受阶段上限与全局上限约束，死亡后名额自然释放
	int32 Alive = 0;
	for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
	{
		if (It->Health > 0.f)
		{
			++Alive;
		}
	}

	const int32 Limit = FMath::Min(Stage.MaxAliveEnemies, GlobalMaxAliveEnemies);
	if (Alive >= FMath::Max(0, Limit))
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

	AEnemyCharacter* Enemy = World->SpawnActor<AEnemyCharacter>(Stage.EnemyClass, GetActorTransform(), Params);
	if (!Enemy)
	{
		return;
	}

	if (!Enemy->GetController())
	{
		Enemy->SpawnDefaultController();
	}

	// 后期阶段用移速倍率做出"强化怪"变体。
	// 2026-12-07：这一处 `*=` 也走统一入口（内含上限夹紧），否则它就是"怪物移动速度太快"的
	// 另一个来源——尤其它跟编队调度器叠加时。非 AMJEnemyBase 的敌人（如巡逻守卫）刻意不动它。
	if (AMJEnemyBase* MJEnemy = Cast<AMJEnemyBase>(Enemy))
	{
		MJEnemy->ApplyWalkSpeed(MJEnemy->GetCharacterMovement()->MaxWalkSpeed * FMath::Max(0.01f, Stage.SpeedMultiplier));
	}
	else if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
	{
		Movement->MaxWalkSpeed *= FMath::Max(0.01f, Stage.SpeedMultiplier);
	}

	OnWaveSpawned.Broadcast();
}
