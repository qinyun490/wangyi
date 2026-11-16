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
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps ) const override;
	
	UFUNCTION()
	void OnRep_Health();
	
	UFUNCTION()
	void OnRep_CurrentWeapon();
};
