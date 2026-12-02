// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Shooting.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "DrawDebugHelpers.h"
#include "Characters/CombatCharacter.h"
#include "Net/UnrealNetwork.h"

void AWeapon_Shooting::BeginPlay()
{
	Super::BeginPlay();
	if (!WeaponData) return;
	CurrentAmmo = WeaponData->MagazineSize;
	CurrentSpread = WeaponData->BaseSpread;
}

void AWeapon_Shooting::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);   // 累加 FireCooldownTimer
	if (!WeaponData) return;

	if (bIsReloading)
	{
		ReloadTimer += DeltaTime;
		if (ReloadTimer >= WeaponData->ReloadTime)
		{
			ReloadTimer = 0.0f;
			CurrentAmmo = WeaponData->MagazineSize;
			bIsReloading = false;
		}
	}

	if (!bIsFiring)
	{
		const float Floor = GetSpreadFloor();
		if (CurrentSpread > Floor)
		{
			CurrentSpread = FMath::Max(CurrentSpread - WeaponData->SpreadRecoverySpeed * DeltaTime, Floor);
		}
	}
}

float AWeapon_Shooting::GetSpreadFloor() const
{
	if (!WeaponData)
	{
		return 0.f;
	}
	// 瞄准时收紧：AimSpreadScale 默认 0.35，也就是瞄准期间最紧只有基础扩散的 35%
	return bIsAiming ? WeaponData->BaseSpread * WeaponData->AimSpreadScale : WeaponData->BaseSpread;
}

int32 AWeapon_Shooting::GetMagazineSize() const
{
	return WeaponData ? WeaponData->MagazineSize : 0;
}

void AWeapon_Shooting::Fire(FVector StartLocation, FVector AimDirection)
{
	if (!WeaponData) return;
	if (bIsReloading) return;
	if (CurrentAmmo <= 0) return;
	if (FireCooldownTimer < 1.0f / WeaponData->RateOfFire) return;
	if (!bIsAttacking) return;
	if (!WeaponData->bIsAutomatic) bIsAttacking = false;

	FireCooldownTimer = 0.0f;
	CurrentAmmo--;
	bIsFiring = true;

	FVector SpreadDirection = FMath::VRandCone(AimDirection, FMath::DegreesToRadians(CurrentSpread));
	const FVector Start = StartLocation;
	const FVector End = Start + SpreadDirection * WeaponData->MaxRange;

	CurrentSpread += WeaponData->BaseSpread * (bIsAiming ? WeaponData->AimSpreadScale : 1.f);

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(GetOwner());

	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECollisionChannel::ECC_Pawn, Params))
	{
		if (AActor* HitActor = Hit.GetActor())
		{
			// 用点伤害把命中信息（命中组件、命中点）一起传过去：
			// 怪物要按"打中哪个部位"乘倍率（头2×/躯干1×/四肢0.7×），没有 HitInfo 就只能一律算躯干。
			const float FinalDamage = WeaponData->Damage * DamageMultiplier;
			FPointDamageEvent DamageEvent(FinalDamage, Hit, SpreadDirection, nullptr);
			HitActor->TakeDamage(FinalDamage, DamageEvent, GetShooterController(), this);
		}
	}

	DrawDebugLine(GetWorld(), Start, End, FColor::Red, false, 10.0f);
}

void AWeapon_Shooting::StopFire()
{
	bIsFiring = false;
	bIsAttacking = true;
}

void AWeapon_Shooting::Reload()
{
	if (!WeaponData) return;
	if (bIsReloading) return;
	if (CurrentAmmo == WeaponData->MagazineSize) return;

	bIsReloading = true;
	ReloadTimer = 0.0f;
}

void AWeapon_Shooting::AimDownSights()
{
	if (!WeaponData || bIsAiming) return;
	bIsAiming = true;
	// 按下右键的瞬间就收一截，不用等 Tick 慢慢恢复——手感上要"一按就准"
	CurrentSpread = FMath::Min(CurrentSpread, GetSpreadFloor());
}

void AWeapon_Shooting::StopAimDownSights()
{
	// 松开右键只是回到普通扩散地板；已经涨上去的扩散照旧由 Tick 按恢复速度收回
	bIsAiming = false;
}

void AWeapon_Shooting::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWeapon_Shooting, CurrentAmmo);
}

void AWeapon_Shooting::OnRep_Ammo()
{
	if (ACombatCharacter* OwnerChar = Cast<ACombatCharacter>(GetOwner()))
	{
		OwnerChar->RefreshHUD();
	}
}
