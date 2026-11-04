// 系统：属性 / 职责：基础属性 + 临时增益（移速/生命/拾取范围），轻量替代 GAS / 信号：OnAttributeChanged / 方法：ApplyBoon, RemoveBoon, GetModifiedValue / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
// 系统：属性 / 职责：基础属性 + 临时增益（移速/生命/拾取范围），轻量替代 GAS / 信号：OnAttributeChanged / 方法：ApplyBoon, RemoveBoon, GetModifiedValue / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MJAttributeComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnAttributeChanged, FName, AttributeName);

/**
 * 轻量属性组件。存储基础值 + 临时 buff 列表 + 过期时间，
 * 支持"本局有效、死亡重置"。避免引入沉重的 GAS。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UMJAttributeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMJAttributeComponent();

	// 属性增益记录
	USTRUCT(BlueprintType)
	struct FBoonEntry
	{
		GENERATED_BODY()

		UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
		FName AttributeName;        // 如 "MoveSpeed", "MaxHealth"

		UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
		float Value;                // 增益数值（加成）

		UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
		float DurationSeconds;      // 持续时间，<=0 表示永久

		UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Boon")
		float ElapsedSeconds = 0.f; // 已过时间
	};

public:
	// 应用临时增益
	UFUNCTION(BlueprintCallable, Category = "Attributes")
	void ApplyBoon(FName AttributeName, float Value, float DurationSeconds);

	// 移除指定属性的增益
	UFUNCTION(BlueprintCallable, Category = "Attributes")
	void RemoveBoon(FName AttributeName);

	// 获取修正后的属性值（基础值 + 所有有效增益之和）
	UFUNCTION(BlueprintCallable, Category = "Attributes")
	float GetModifiedValue(FName AttributeName, float BaseValue) const;

	// 每帧更新增益剩余时间（由拥有者调用）
	void TickAttributes(float DeltaSeconds);

	// 重置所有增益（死亡/重开时调用）
	void ResetAllBoons();

	// 属性变更广播
	UPROPERTY(BlueprintAssignable, Category = "Attributes")
	FOnAttributeChanged OnAttributeChanged;

protected:
	// 当前有效的增益列表
	UPROPERTY()
	TArray<FBoonEntry> ActiveBoons;
};
