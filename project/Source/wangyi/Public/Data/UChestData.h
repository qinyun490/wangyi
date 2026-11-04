// 系统：数据 / 职责：宝箱数据资产，定义稀有度、掉落表、连锁组 ID、是否陷阱箱 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被宝箱 Actor 引用
// 系统：数据 / 职责：宝箱数据资产，定义稀有度、掉落表、连锁组 ID、是否陷阱箱 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被宝箱 Actor 引用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UChestData.generated.h"

UENUM(BlueprintType)
enum class EChestRarity : uint8
{
	Common   UMETA(DisplayName = "普通"),
	Uncommon UMETA(DisplayName = "不常见"),
	Rare     UMETA(DisplayName = "稀有"),
	Epic     UMETA(DisplayName = "史诗"),
	Legendary UMETA(DisplayName = "传说")
};

/**
 * 宝箱数据资产。定义宝箱掉落内容、稀有度、连锁关系等静态属性。
 */
UCLASS()
class WANGYI_API UChestData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	FName ChestID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	EChestRarity Rarity = EChestRarity::Common;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	int32 GoldReward = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest")
	FName RelicID; // 关联的遗物 ID（可选）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	bool bTriggersChain = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	FName ChainGroupID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chain")
	bool bIsTrap = false; // 陷阱箱：开启刷怪或扣血
};
