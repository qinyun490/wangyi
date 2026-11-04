// 系统：数据 / 职责：临时增益数据资产，定义类型、数值、价格、时长 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被商店引用
// 系统：数据 / 职责：临时增益数据资产，定义类型、数值、价格、时长 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被商店引用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UBoonData.generated.h"

UENUM(BlueprintType)
enum class EBoonType : uint8
{
	MoveSpeed     UMETA(DisplayName = "移速"),
	MaxHealth     UMETA(DisplayName = "最大生命"),
	PickupRange   UMETA(DisplayName = "拾取范围")
};

/**
 * 增益数据资产。定义商店出售的临时增益属性。
 */
UCLASS()
class WANGYI_API UBoonData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	FName BoonID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	EBoonType Type = EBoonType::MoveSpeed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	float Value = 0.f;       // 增益数值（如移速 +50）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	int32 Price = 50;        // 金币价格

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	float DurationSeconds = 0.f; // <=0 表示本局永久

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
	bool bLimitOncePerRun = true; // 每局限买一次
};
