#include "Components/MJHealthComponent.h"

UMJHealthComponent::UMJHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float UMJHealthComponent::TakeDamage(float DamageAmount)
{
	if (bIsDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	const float ActualDamage = FMath::Clamp(DamageAmount, 0.f, CurrentHealth);
	CurrentHealth -= ActualHealth;
	CurrentHealth -= ActualDamage;

	OnDamageTaken.Broadcast(ActualDamage, CurrentHealth);

	if (CurrentHealth <= 0.f && !bIsDead)
	{
		bIsDead = true;
		CurrentHealth = 0.f;
		OnDeath.Broadcast();
	}

	return ActualDamage;
}

void UMJHealthComponent::Heal(float Amount)
{
	if (bIsDead || Amount <= 0.f)
	{
		return;
	}

	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.f, MaxHealth);
}

void UMJHealthComponent::SetMaxHealth(float NewMaxHealth)
{
	if (NewMaxHealth <= 0.f)
	{
		return;
	}

	MaxHealth = NewMaxHealth;
	if (CurrentHealth > MaxHealth)
	{
		CurrentHealth = MaxHealth;
	}
}

void UMJHealthComponent::Reset()
{
	CurrentHealth = MaxHealth;
	bIsDead = false;
}
