// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/SurvivalGameMode.h"
#include "AI/EnemyCharacter.h"
#include "Game/SurvivalGameState.h"
#include "Characters/CombatPlayerCharacter.h"
#include "AI/EnemyAIController.h"
#include "Player/MatchPlayerController.h"
#include "Player/MatchPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "EngineUtils.h"  

ASurvivalGameMode::ASurvivalGameMode()
{
	// 玩家默认生成玩家专属角色
	DefaultPawnClass = ACombatPlayerCharacter::StaticClass();
	PlayerStateClass = AMatchPlayerState::StaticClass();
	GameStateClass = ASurvivalGameState::StaticClass();
}

void ASurvivalGameMode::HandleDeath(AController* DeadController, AController* AttackController)
{
    Super::HandleDeath(DeadController, AttackController);
	if (AEnemyAIController* AC = Cast<AEnemyAIController>(DeadController))
	{
		FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &ASurvivalGameMode::RespawnAI);
		FTimerHandle RespawnHandle; GetWorldTimerManager().SetTimer(RespawnHandle, Delegate, FMath::Max(0.1f, RespawnDelay), false);
	}
	
	if (AMatchPlayerController* PC = Cast<AMatchPlayerController>(DeadController))
	{
		AMatchPlayerState* PS = PC->GetPlayerState<AMatchPlayerState>();
		if (PS)
		{
			PS->Death += 1; PS->OnRep_Death();
			PS->ForceNetUpdate();
		}
		const TWeakObjectPtr<AController> WeakController(DeadController);
        FTimerDelegate Delegate = FTimerDelegate::CreateWeakLambda(this, [this, WeakController]()
        {
            if (WeakController.IsValid()) RespawnPlayer(WeakController.Get());
        });
		FTimerHandle RespawnHandle; GetWorldTimerManager().SetTimer(RespawnHandle, Delegate, FMath::Max(0.1f, RespawnDelay), false);
	}
	
	if (AMatchPlayerController* PC = Cast<AMatchPlayerController>(AttackController))
	{
		AMatchPlayerState* PS = PC->GetPlayerState<AMatchPlayerState>();
		if (PS && AttackController != DeadController) { ++PS->Kills; PS->OnRep_Kills(); PS->ForceNetUpdate(); }
		if (PS && PS->Kills >= Killmit) HandleWin(PC);
	}
	return;
}

void ASurvivalGameMode::HandleWin(AMatchPlayerController* PlayerController)
{
	if (!PlayerController) return;
	FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this,&ASurvivalGameMode::ResetLevel);
	GetWorldTimerManager().SetTimer(WinTimerHandle, Delegate, 3.0f, false);
}

void ASurvivalGameMode::BeginPlay()
{
	Super::BeginPlay();
	AIPoints.Empty();
	UWorld* World = GetWorld();
	if (!World) return;
	for (TActorIterator<ATargetPoint> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("AIPoint")))
		{
			AIPoints.Add(*It);
		}
	}
}

void ASurvivalGameMode::RespawnPlayer(AController* Controller)
{
	if (!IsValid(Controller)) return;
	
	if (APlayerController* PC = Cast<APlayerController>(Controller)) { PC->ChangeState(NAME_Playing); PC->ClientGotoState(NAME_Playing); }
    RestartPlayer(Controller);
}

void ASurvivalGameMode::RespawnAI()
{
	if (!AIPawnClass) return;
	if (!AIControllerClass) return;

	FVector SpawnLoc = FVector::ZeroVector;
	FRotator SpawnRot = FRotator::ZeroRotator;

	if (AIPoints.Num() > 0)
	{
		int32 Index = FMath::RandRange(0, AIPoints.Num() - 1);
		SpawnLoc = AIPoints[Index]->GetActorLocation();
		SpawnRot = AIPoints[Index]->GetActorRotation();
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	APawn* NewAI = GetWorld()->SpawnActor<APawn>(AIPawnClass, SpawnLoc, SpawnRot, SpawnParams);
	if (!NewAI) return;

	AEnemyAIController* NewController = GetWorld()->SpawnActor<AEnemyAIController>(AIControllerClass, SpawnLoc, SpawnRot, SpawnParams);
	if (NewController)
	{
		NewController->Possess(NewAI);
	}
}
