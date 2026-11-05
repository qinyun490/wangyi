#include "Systems/MJGameInstance.h"
#include "Systems/MJSaveSystem.h"
#include "Systems/MJSaveGame.h"
#include "Kismet/GameplayStatics.h"

UMJGameInstance::UMJGameInstance()
{
}

void UMJGameInstance::Init()
{
	Super::Init();

	SaveSystem = NewObject<UMJSaveSystem>(this);
	SaveSystem->Initialize(this);
	SaveSystem->LoadSave();

	if (UMJSaveGame* SaveData = SaveSystem->GetSaveGame())
	{
		CachedTotalExtractedValue = SaveData->TotalExtractedValue;
		CachedHighestScore = SaveData->HighestScore;
	}
}

int64 UMJGameInstance::GetTotalExtractedValue() const
{
	return CachedTotalExtractedValue;
}

void UMJGameInstance::SetTotalExtractedValue(int64 Value)
{
	CachedTotalExtractedValue = Value;
	if (UMJSaveGame* SaveData = SaveSystem->GetSaveGame())
	{
		SaveData->TotalExtractedValue = Value;
		SaveSystem->SaveGame();
	}
}

int64 UMJGameInstance::GetHighestScore() const
{
	return CachedHighestScore;
}

void UMJGameInstance::SetHighestScore(int64 Value)
{
	CachedHighestScore = Value;
	if (UMJSaveGame* SaveData = SaveSystem->GetSaveGame())
	{
		SaveData->HighestScore = Value;
		SaveSystem->SaveGame();
	}
}
void UMJGameInstance::RequestSave()
{
	if (SaveSystem)
	{
		SaveSystem->SaveGame();
	}
}
