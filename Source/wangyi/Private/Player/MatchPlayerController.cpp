// Fill out your copyright notice in the Description page of Project Settings.


#include "Player/MatchPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "UI/PlayerHUDWidget.h"
#include "Blueprint/UserWidget.h"
#include "Characters/CombatCharacter.h"
#include "UI/RoomMenuWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Game/LobbyGameState.h"
#include "Game/LoadGameModeBase.h"


void AMatchPlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	if (!IsLocalController()) return;
	
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		if (DefaultMappingContext) Subsystem->AddMappingContext(DefaultMappingContext, 0);
	}
	
	const FString MapName = UGameplayStatics::GetCurrentLevelName(this, true);
    if (bShowRoomMenuOnStartup && RoomMenuWidgetClass && (MapName == TEXT("LobbyMap") || MapName == TEXT("NewMap3")))
    {
        RoomMenu = CreateWidget<URoomMenuWidget>(this, RoomMenuWidgetClass);
        if (RoomMenu) RoomMenu->AddToViewport(100);
    }
    if (HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UPlayerHUDWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
	}
}

void AMatchPlayerController::ServerCreateRoom_Implementation(FRoomInfo RoomInfo)
{
	// 先让大厅 GameMode 启动一个对战服务器进程拿到地址;失败则退回单进程跳地图
	FString Address = TEXT("BattleMap");
	if (ALoadGameModeBase* LobbyGM = GetWorld()->GetAuthGameMode<ALoadGameModeBase>())
	{
		const FString Spawned = LobbyGM->SpawnRoomServer();
		if (!Spawned.IsEmpty()) Address = Spawned;
	}
	RoomInfo.ServerAddress = Address;

	if (ALobbyGameState* GS = GetWorld()->GetGameState<ALobbyGameState>())
	{
		GS->AddRoom(RoomInfo);
	}
}

void AMatchPlayerController::ServerJoinRoom_Implementation(int32 RoomIndex)
{
	if (ALobbyGameState* GS = GetWorld()->GetGameState<ALobbyGameState>())
	{
		if (GS->Rooms.IsValidIndex(RoomIndex))
		{
			ClientTravel(GS->Rooms[RoomIndex].ServerAddress, ETravelType::TRAVEL_Absolute);
		}
	}
}

void AMatchPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!IsLocalController()) return;
	ACombatCharacter* Ch = Cast<ACombatCharacter>(InPawn);
	if (Ch) Ch->RefreshHUD();
}
