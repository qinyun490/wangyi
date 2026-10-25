// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Shotgun.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "DrawDebugHelpers.h"

void AWeapon_Shotgun::Fire(FVector StartLocation, FVector AimDirection)
{
	// 前半段:和基类一样的共用检查(数据、换弹、冷却、是否允许开火)
	if (!WeaponData) return;
	if (bIsReloading) return;
	if (CurrentAmmo <= 0) return;
	if (FireCooldownTimer < 1.0f / WeaponData->RateOfFire) return;
	if (!bIsAttacking) return;
	if (!WeaponData->bIsAutomatic) bIsAttacking = false;

	FireCooldownTimer = 0.0f;
	CurrentAmmo--;
	bIsFiring = true;

	// 后半段:和基类的区别——不是 1 条射线,而是 PelletCount 条,各自随机扩散
	const int32 PelletCount = FMath::Max(1, WeaponData->PelletCount);
	for (int32 i = 0; i < PelletCount; ++i)
	{
		FVector SpreadDirection = FMath::VRandCone(AimDirection, FMath::DegreesToRadians(CurrentSpread));
		const FVector End = StartLocation + SpreadDirection * WeaponData->MaxRange;

		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		Params.AddIgnoredActor(GetOwner());

		if (GetWorld()->LineTraceSingleByChannel(Hit, StartLocation, End, ECollisionChannel::ECC_Pawn, Params))
		{
			if (AActor* HitActor = Hit.GetActor())
			{
				HitActor->TakeDamage(WeaponData->Damage, FDamageEvent(), GetShooterController(), this);
			}
		}

		DrawDebugLine(GetWorld(), StartLocation, End, FColor::Red, false, 10.0f);
	}

	CurrentSpread += WeaponData->BaseSpread;
}
