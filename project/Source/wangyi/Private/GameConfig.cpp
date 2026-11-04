#include "GameConfig.h"

UGameConfig::UGameConfig()
{
}

FGameConfigData UGameConfig::GetGameConfig() const
{
	return GameConfig;
}

FEnemyConfigData UGameConfig::GetEnemyConfig(FName EnemyID) const
{
	if (EnemyConfigs.Contains(EnemyID))
	{
		return EnemyConfigs[EnemyID];
	}
	return FEnemyConfigData();
}

FBoonData UGameConfig::GetBoonConfig(FName BoonID) const
{
	if (BoonConfigs.Contains(BoonID))
	{
		return BoonConfigs[BoonID];
	}
	return FBoonData();
}

FRelicData UGameConfig::GetRelicConfig(FName RelicID) const
{
	if (RelicConfigs.Contains(RelicID))
	{
		return RelicConfigs[RelicID];
	}
	return FRelicData();
}

FChestData UGameConfig::GetChestConfig(FName ChestID) const
{
	if (ChestConfigs.Contains(ChestID))
	{
		return ChestConfigs[ChestID];
	}
	return FChestData();
}

void UGameConfig::LoadFromDataTable(UDataTable* InGameConfigTable, UDataTable* InEnemyTable, UDataTable* InBoonTable, UDataTable* InRelicTable, UDataTable* InChestTable)
{
	if (bLoaded) return;

	if (InGameConfigTable)
	{
		for (const auto& Pair : InGameConfigTable->GetRowMap())
		{
			if (const FGameConfigData* Row = Cast<FGameConfigData>(Pair.Value))
			{
				GameConfig = *Row;
				break;
			}
		}
	}

	if (InEnemyTable)
	{
		for (const auto& Pair : InEnemyTable->GetRowMap())
		{
			if (const FEnemyConfigData* Row = Cast<FEnemyConfigData>(Pair.Value))
			{
				EnemyConfigs.Add(Row->EnemyID, *Row);
			}
		}
	}

	if (InBoonTable)
	{
		for (const auto& Pair : InBoonTable->GetRowMap())
		{
			if (const FBoonData* Row = Cast<FBoonData>(Pair.Value))
			{
				BoonConfigs.Add(Row->BoonID, *Row);
			}
		}
	}

	if (InRelicTable)
	{
		for (const auto& Pair : InRelicTable->GetRowMap())
		{
			if (const FRelicData* Row = Cast<FRelicData>(Pair.Value))
			{
				RelicConfigs.Add(Row->RelicID, *Row);
			}
		}
	}

	if (InChestTable)
	{
		for (const auto& Pair : InChestTable->GetRowMap())
		{
			if (const FChestData* Row = Cast<FChestData>(Pair.Value))
			{
				ChestConfigs.Add(Row->ChestID, *Row);
			}
		}
	}

	bLoaded = true;
}
