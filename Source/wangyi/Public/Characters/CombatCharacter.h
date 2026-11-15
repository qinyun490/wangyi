// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CombatCharacter.generated.h"

class AWeapon_Base;
class UAIPerceptionStimuliSourceComponent;
class AController;

/**
 * AI 与玩家共有的角色基类:血量、受伤、死亡、武器、移动参数、感知刺激源。
 * 玩家独有部分见 ACombatPlayerCharacter,AI 独有部分见 AEnemyCharacter。
 */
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
