#include "Systems/MJSaveSystem.h"
#include "Systems/MJSaveGame.h"
#include "Kismet/GameplayStatics.h"

UMJSaveSystem::UMJSaveSystem()
{
}

void UMJSaveSystem::Initialize(UMJGameInstance* InGameInstance)
{
	GameInstance = InGameInstance;
}

void UMJSaveSystem::LoadSave()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, UserIndex))
	{
		SaveGame = Cast<UMJSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, UserIndex));
	}
	if (!SaveGame)
	{
		SaveGame = Cast<UMJSaveGame>(UGameplayStatics::CreateSaveGameObject(UMJSaveGame::StaticClass()));
	}
	OnSaveLoaded.Broadcast();
}

void UMJSaveSystem::SaveGame()
{
	if (SaveGame)
	{
		UGameplayStatics::SaveGameToSlot(SaveGame, SaveSlotName, UserIndex);
		OnSaveSaved.Broadcast();
	}
}
