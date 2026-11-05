#include "Components/MJCombatComponent.h"

UMJCombatComponent::UMJCombatComponent()
{
	// 射击间隔与换弹计时由拥有者显式调 TickCombat 驱动
	PrimaryComponentTick.bCanEverTick = false;
	CurrentAmmo = MaxAmmo;
}

bool UMJCombatComponent::Fire()
{
	if (bIsReloading || CurrentAmmo <= 0)
	{
		return false;
	}
	if (FireCooldownTimer < FireInterval)
	{
		return false;
	}

	FireCooldownTimer = 0.f;
	--CurrentAmmo;
	OnFire.Broadcast();
	return true;
}

bool UMJCombatComponent::Reload()
{
	// 已满弹不需要换弹，否则会白吃掉一次读条
	if (bIsReloading || CurrentAmmo >= MaxAmmo)
	{
		return false;
	}

	bIsReloading = true;
	ReloadTimer = 0.f;
	OnReload.Broadcast();
	return true;
}

void UMJCombatComponent::TickCombat(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f)
	{
		return;
	}

	FireCooldownTimer += DeltaSeconds;

	if (!bIsReloading)
	{
		return;
	}

	ReloadTimer += DeltaSeconds;
	if (ReloadTimer >= ReloadTime)
	{
		ReloadTimer = 0.f;
		CurrentAmmo = MaxAmmo;
		bIsReloading = false;
	}
}

void UMJCombatComponent::Reset()
{
	CurrentAmmo = MaxAmmo;
	FireCooldownTimer = 0.f;
	ReloadTimer = 0.f;
	bIsReloading = false;
}
