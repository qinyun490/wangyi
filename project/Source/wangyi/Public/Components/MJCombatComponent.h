// 系统：战斗 / 职责：射击/伤害计算/射击间隔/换弹 / 信号：OnFire, OnReload / 方法：Fire, Reload, GetCurrentAmmo, GetMaxAmmo / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
// 系统：战斗 / 职责：射击/伤害计算/射击间隔/换弹 / 信号：OnFire, OnReload / 方法：Fire, Reload, GetCurrentAmmo, GetMaxAmmo / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MJCombatComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFire);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnReload);

/**
 * 战斗组件。封装射击、换弹、弹药管理。与 AWeapon_Base 解耦，
 * 角色通过此组件发起射击，由武器类执行具体表现。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UMJCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMJCombatComponent();

	// ==== 配置 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float FireInterval = 0.1f;        // 射击间隔（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	int32 MaxAmmo = 30;               // 弹匣容量

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float ReloadTime = 2.0f;          // 换弹时间（秒）

	// ==== 事件 ====
	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FOnFire OnFire;

	UPROPERTY(BlueprintAssignable, Category = "Combat")
	FOnReload OnReload;

public:
	// 射击。返回是否成功射击（弹药足够且未在换弹中）。
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool Fire();

	// 换弹。返回是否开始换弹。
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool Reload();

	UFUNCTION(BlueprintPure, Category = "Combat")
	int32 GetCurrentAmmo() const { return CurrentAmmo; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	int32 GetMaxAmmo() const { return MaxAmmo; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsReloading() const { return bIsReloading; }

	UFUNCTION(BlueprintPure, Category = "Combat")
	float GetFireInterval() const { return FireInterval; }

	// 每帧更新（处理换弹计时器、射击间隔）
	void TickCombat(float DeltaSeconds);

	// 重置（重开时调用）
	void Reset();

protected:
	int32 CurrentAmmo = 0;
	float FireCooldownTimer = 0.f;
	float ReloadTimer = 0.f;
	bool bIsReloading = false;
};
