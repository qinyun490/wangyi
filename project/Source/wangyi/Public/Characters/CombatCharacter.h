// 系统：角色 / 职责：AI与玩家共有的角色基类，包含血量、受伤、死亡、武器、移动参数、感知刺激源 / 信号：无 / 方法：BeginPlay, Tick, Died, TakeDamage, RefreshHUD, GetLifetimeReplicatedProps, OnRep_Health, OnRep_CurrentWeapon / 依赖：ACharacter, AWeapon_Base, UAIPerceptionStimuliSourceComponent
// 挂载场景：作为MJBaseCharacter的实际实现，被AMyCharacter和AEnemyCharacter继承
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CombatCharacter.generated.h"

class AWeapon_Base;
class UAIPerceptionStimuliSourceComponent;
class AController;

UCLASS()
class WANGYI_API ACombatCharacter : public ACharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UAIPerceptionStimuliSourceComponent* PerceptionSource;

public:

	UPROPERTY(EditAnywhere, Category = "Weapon")
	AWeapon_Base* PrimaryWeapon;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	AWeapon_Base* SecondaryWeapon;

	UPROPERTY(EditAnywhere, Category = "Weapon", ReplicatedUsing = OnRep_CurrentWeapon)
	AWeapon_Base* CurrentWeapon;
	
	UPROPERTY(EditAnywhere, Category = "Weapon")
	TArray<AWeapon_Base*> Weapons;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	TSubclassOf<AWeapon_Base> WeaponClass;

	UPROPERTY(EditAnywhere, Category = "value", ReplicatedUsing = OnRep_Health)
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category = "value")
	float MaxHealth = 100.0f;

 	UPROPERTY()
	AController* LastAttacker = nullptr;
	
	UPROPERTY()
	float RespawnDelay = 2.0f; 

public:
	ACombatCharacter();

protected:
	virtual void BeginPlay() override;

	// 死亡收尾。默认实现就是立即 Destroy()；派生类可覆盖它来延后销毁
	// （例如 AEnemyCharacter 要等死亡动画播完才销毁）。
	virtual void FinishDeath();

public:
	virtual void Tick(float DeltaTime) override;
	
	virtual void Died();

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	
	virtual void RefreshHUD();

	// ==== 战斗态（被怪物发现）====
	// 玩法层只维护"有没有怪发现我"这一个状态，颜色/位置/画法全由 UI 层决定
	// （通用规范：玩法层只喂数值，UI 层只画）。
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bInCombat = false;

	// 由怪物在感知到/失去玩家时调用。用集合而不是计数器：同一只怪重复报告不会累加，
	// 怪被销毁后弱引用自动失效，不会把玩家永久钉在战斗态。
	void NotifyDetectedBy(AActor* Detector, bool bDetected);

	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsInCombat() const { return bInCombat; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps ) const override;
	
	UFUNCTION()
	void OnRep_Health();
	
	UFUNCTION()
	void OnRep_CurrentWeapon();

private:
	// 正在感知到我的怪（弱引用：怪被销毁后自动失效）
	TSet<TWeakObjectPtr<AActor>> CombatDetectors;

	// 最后一个怪失去目标后，还要等多久才脱战。写在 Tick 里倒数、而不是挂 timer：
	// 这样自动化测试可以直接 Tick(10.f) 把时间推过去，不必真等 3 秒。
	// 留宽限是为了避免"怪眨眼丢掉视野"导致血条颜色来回闪。
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0"))
	float CombatExitGraceSeconds = 3.f;

	// 当前宽限剩余（仅在没有任何怪盯着我时倒数）
	float CombatExitCountdown = 0.f;
};
