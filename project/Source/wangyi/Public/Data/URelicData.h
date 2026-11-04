// 系统：数据 / 职责：遗物数据资产，定义名称、图标、带出价值 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被遗物拾取物引用
// 系统：数据 / 职责：遗物数据资产，定义名称、图标、带出价值 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被遗物拾取物引用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "URelicData.generated.h"

#include "Engine/Texture2D.h"

/**
 * 遗物数据资产。定义可带出结算的高价值战利品属性。
 */
UCLASS()
class WANGYI_API URelicData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	FName RelicID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	class UTexture2D* Icon = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	int32 ExtractionValue = 0; // 带出结算价值

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relic")
	float Weight = 1.f; // 掉落权重
};
