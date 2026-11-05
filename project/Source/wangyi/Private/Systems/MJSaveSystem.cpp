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
		SaveGameData = Cast<UMJSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, UserIndex));
	}
	if (!SaveGameData)
	{
		SaveGameData = Cast<UMJSaveGame>(UGameplayStatics::CreateSaveGameObject(UMJSaveGame::StaticClass()));
	}
	OnSaveLoaded.Broadcast();
}

void UMJSaveSystem::SaveGame()
{
	if (SaveGameData)
	{
		UGameplayStatics::SaveGameToSlot(SaveGameData, SaveSlotName, UserIndex);
		OnSaveSaved.Broadcast();
	}
}
