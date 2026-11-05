#include "Systems/MJTideSystem.h"

#include "AI/EnemyCharacter.h"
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

	// 后期阶段用移速倍率做出"强化怪"变体
	if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
	{
		Movement->MaxWalkSpeed *= FMath::Max(0.01f, Stage.SpeedMultiplier);
	}

	OnWaveSpawned.Broadcast();
}
