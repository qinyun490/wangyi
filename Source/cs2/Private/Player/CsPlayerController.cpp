// Fill out your copyright notice in the Description page of Project Settings.


#include "Player/CsPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "UI/CsUserWidget.h"
#include "Blueprint/UserWidget.h"
#include "Characters/CsCharacter.h"
#include "UI/CsRoomMenuWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Game/CsGameStateBase.h"
#include "Game/LoadGameModeBase.h"


void ACsPlayerController::BeginPlay()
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
        RoomMenu = CreateWidget<UCsRoomMenuWidget>(this, RoomMenuWidgetClass);
        if (RoomMenu) RoomMenu->AddToViewport(100);
    }
    if (HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UCsUserWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
	}
}

void ACsPlayerController::ServerCreateRoom_Implementation(FRoomInfo RoomInfo)
{
	// 先让大厅 GameMode 启动一个对战服务器进程拿到地址;失败则退回单进程跳地图
	FString Address = TEXT("BattleMap");
	if (ALoadGameModeBase* LobbyGM = GetWorld()->GetAuthGameMode<ALoadGameModeBase>())
	{
		const FString Spawned = LobbyGM->SpawnRoomServer();
		if (!Spawned.IsEmpty()) Address = Spawned;
	}
	RoomInfo.ServerAddress = Address;

	if (ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>())
	{
		GS->AddRoom(RoomInfo);
	}
}

void ACsPlayerController::ServerJoinRoom_Implementation(int32 RoomIndex)
{
	if (ACsGameStateBase* GS = GetWorld()->GetGameState<ACsGameStateBase>())
	{
		if (GS->Rooms.IsValidIndex(RoomIndex))
		{
			ClientTravel(GS->Rooms[RoomIndex].ServerAddress, ETravelType::TRAVEL_Absolute);
		}
	}
}

void ACsPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!IsLocalController()) return;
	ACsCharacter* Ch = Cast<ACsCharacter>(InPawn);
	if (Ch) Ch->RefreshHUD();
}
