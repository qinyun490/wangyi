// 普通宝箱的数据资产：掉落内容和开箱后的处理策略均可在编辑器配置。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ChestData.generated.h"

USTRUCT(BlueprintType)
struct FChestLootEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot")
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Loot", meta = (ClampMin = "1"))
	int32 Quantity = 1;
};

UCLASS(BlueprintType)
class WANGYI_API UChestData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chest")
	FText DisplayName;

	// 同一 ItemID 可出现多行，开箱前会合并数量做一次容量预检。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chest")
	TArray<FChestLootEntry> LootEntries;

	// 普通宝箱默认开完即从场景移除；需要保留“已开启”外观时关闭。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chest")
	bool bDestroyAfterOpen = true;
};
