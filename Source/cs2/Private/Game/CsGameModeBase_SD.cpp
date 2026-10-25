// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/CsGameModeBase_SD.h"
#include "AI/CsAICharacter.h"
#include "Game/CsGameStateBase_SD.h"
#include "Characters/CsPlayerCharacter.h"
#include "AI/CsAIController.h"
#include "Player/CsPlayerController.h"
#include "Player/CsPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "EngineUtils.h"  

ACsGameModeBase_SD::ACsGameModeBase_SD()
{
	// 玩家默认生成玩家专属角色
	DefaultPawnClass = ACsPlayerCharacter::StaticClass();
	PlayerStateClass = ACsPlayerState::StaticClass();
	GameStateClass = ACsGameStateBase_SD::StaticClass();
}

void ACsGameModeBase_SD::HandleDeath(AController* DeadController, AController* AttackController)
{
    Super::HandleDeath(DeadController, AttackController);
	if (ACsAIController* AC = Cast<ACsAIController>(DeadController))
	{
		FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &ACsGameModeBase_SD::RespawnAI);
		FTimerHandle RespawnHandle; GetWorldTimerManager().SetTimer(RespawnHandle, Delegate, FMath::Max(0.1f, RespawnDelay), false);
	}
	
	if (ACsPlayerController* PC = Cast<ACsPlayerController>(DeadController))
	{
		ACsPlayerState* PS = PC->GetPlayerState<ACsPlayerState>();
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
	
	if (ACsPlayerController* PC = Cast<ACsPlayerController>(AttackController))
	{
		ACsPlayerState* PS = PC->GetPlayerState<ACsPlayerState>();
		if (PS && AttackController != DeadController) { ++PS->Kills; PS->OnRep_Kills(); PS->ForceNetUpdate(); }
		if (PS && PS->Kills >= Killmit) HandleWin(PC);
	}
	return;
}

void ACsGameModeBase_SD::HandleWin(ACsPlayerController* PlayerController)
{
	if (!PlayerController) return;
	FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this,&ACsGameModeBase_SD::ResetLevel);
	GetWorldTimerManager().SetTimer(WinTimerHandle, Delegate, 3.0f, false);
}

void ACsGameModeBase_SD::BeginPlay()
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

void ACsGameModeBase_SD::RespawnPlayer(AController* Controller)
{
	if (!IsValid(Controller)) return;
	
	if (APlayerController* PC = Cast<APlayerController>(Controller)) { PC->ChangeState(NAME_Playing); PC->ClientGotoState(NAME_Playing); }
    RestartPlayer(Controller);
}

void ACsGameModeBase_SD::RespawnAI()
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

	ACsAIController* NewController = GetWorld()->SpawnActor<ACsAIController>(AIControllerClass, SpawnLoc, SpawnRot, SpawnParams);
	if (NewController)
	{
		NewController->Possess(NewAI);
	}
}
