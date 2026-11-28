// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "CombatCharacter.generated.h"

class URuinsAttributes;
struct FOnAttributeChangeData;

class AWeapon_Base;
class UAIPerceptionStimuliSourceComponent;
class AController;

/**
 * AI 与玩家共有的角色基类:血量、受伤、死亡、武器、移动参数、感知刺激源。
 * 玩家独有部分见 ACombatPlayerCharacter,AI 独有部分见 AEnemyCharacter。
 */
UCLASS(meta=(DisplayName="战斗角色"))
class WANGYI_API ACombatCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="感知刺激源", AllowPrivateAccess = "true"))
	UAIPerceptionStimuliSourceComponent* PerceptionSource;

public:

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="主武器"))
	AWeapon_Base* PrimaryWeapon;

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="副武器"))
	AWeapon_Base* SecondaryWeapon;

	UPROPERTY(EditAnywhere, Category="武器", ReplicatedUsing = OnRep_CurrentWeapon, meta=(DisplayName="当前武器"))
	AWeapon_Base* CurrentWeapon;
	
	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="携带武器"))
	TArray<AWeapon_Base*> Weapons;

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="武器类"))
	TSubclassOf<AWeapon_Base> WeaponClass;

	UPROPERTY(EditAnywhere, Category="数值", ReplicatedUsing = OnRep_Health, meta=(DisplayName="当前生命值"))
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category="数值", ReplicatedUsing=OnRep_Health, meta=(DisplayName="生命上限"))
	float MaxHealth = 100.0f;

 	UPROPERTY()
	AController* LastAttacker = nullptr;
	
	UPROPERTY()
	float RespawnDelay = 2.0f; 

public:
    ACombatCharacter();
    UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystem; }
    const URuinsAttributes* GetVitals() const { return Vitals; }
    void ChangeHealthCapacity(float MaxDelta, float HealthDelta);
protected:
    virtual void PostInitializeComponents() override;
private:
    UPROPERTY(VisibleAnywhere, Category="技能系统") TObjectPtr<UAbilitySystemComponent> AbilitySystem;
    UPROPERTY() TObjectPtr<URuinsAttributes> Vitals;
    bool bVitalsInitialized = false;
    void InitializeVitals();
    void OnLifeChanged(const FOnAttributeChangeData& Change);
    void OnMaxLifeChanged(const FOnAttributeChangeData& Change);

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
