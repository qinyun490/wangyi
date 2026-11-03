// 系统: B 局内商店数据类型
// 职责: 定义强化种类、商品配置与购买结果。
// 信号: 无。
// 方法: 无，纯数据。
// 依赖: 无。

#pragma once

#include "CoreMinimal.h"
#include "ShopTypes.generated.h"

UENUM(BlueprintType)
enum class EShopUpgradeKind : uint8
{
	MoveSpeed UMETA(DisplayName = "Move Speed"),
	MaxHealth UMETA(DisplayName = "Max Health")
};

UENUM(BlueprintType)
enum class EShopPurchaseResult : uint8
{
	Success,
	UnknownOffer,
	MaxedOut,
	NotEnoughGold,
	RunFinished
};

// 一件商品：每次购买提升一级，价格固定，可限制最大购买次数。
USTRUCT(BlueprintType)
struct FShopOffer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	FName OfferID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	EShopUpgradeKind Kind = EShopUpgradeKind::MoveSpeed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop", meta = (ClampMin = "1"))
	int32 Price = 10;

	// 每级加成：MoveSpeed 为百分比（如 10 表示 +10%），MaxHealth 为点数。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop", meta = (ClampMin = "1"))
	int32 AmountPerLevel = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop", meta = (ClampMin = "1"))
	int32 MaxLevel = 3;
};
