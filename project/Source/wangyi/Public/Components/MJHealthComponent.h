// 系统：角色 / 职责：生命值、受伤、死亡、死亡只触发一次 / 信号：OnDeath / 方法：TakeDamage, GetHealth, GetMaxHealth, IsDead / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
// 系统：角色 / 职责：生命值、受伤、死亡、死亡只触发一次 / 信号：OnDeath / 方法：TakeDamage, GetHealth, GetMaxHealth, IsDead / 依赖：UActorComponent
// 挂载场景：角色蓝图中作为组件
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MJHealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeath);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDamageTaken, float, Damage, float, RemainingHealth);

/**
 * 生命值组件。统一受伤/死亡入口，死亡只触发一次。
 * 所有伤害（战斗、迷雾、陷阱）均走此组件，避免分散实现。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UMJHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMJHealthComponent();

	// ==== 配置 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	float CurrentHealth = 100.f;

	// ==== 事件 ====
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDamageTaken OnDamageTaken;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDeath OnDeath;

public:
	// 受伤，返回实际扣血量。死亡只触发一次。
	UFUNCTION(BlueprintCallable, Category = "Health")
	float TakeDamage(float DamageAmount);

	// 治疗
	UFUNCTION(BlueprintCallable, Category = "Health")
	void Heal(float Amount);

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const { return MaxHealth > 0.f ? CurrentHealth / MaxHealth : 0.f; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bIsDead; }

	// 设置最大生命（用于强化）
	UFUNCTION(BlueprintCallable, Category = "Health")
	void SetMaxHealth(float NewMaxHealth);

	// 重置（重开时调用）
	UFUNCTION(BlueprintCallable, Category = "Health")
	void Reset();

private:
	bool bIsDead = false;
};
