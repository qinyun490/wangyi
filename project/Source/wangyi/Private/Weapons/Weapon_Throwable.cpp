// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Throwable.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Projectile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "DrawDebugHelpers.h"

AWeapon_Throwable::AWeapon_Throwable()
{
	ProjectileClass = AWeapon_Projectile::StaticClass();
}

void AWeapon_Throwable::BeginPlay()
{
	Super::BeginPlay();
	if (WeaponData)
	{
		ThrowCount = WeaponData->MagazineSize;  
	}
}

int32 AWeapon_Throwable::GetCurrentAmmo() const
{
	return ThrowCount;
}

int32 AWeapon_Throwable::GetMagazineSize() const
{
	return WeaponData ? WeaponData->MagazineSize : 0;
}

void AWeapon_Throwable::Fire(FVector StartLocation, FVector AimDirection)
{
	if (!WeaponData) return;
	if (ThrowCount <= 0) return;
	if (FireCooldownTimer < 1.0f / WeaponData->RateOfFire) return;

	FireCooldownTimer = 0.0f;
	ThrowCount--;

	const FVector Dir = AimDirection.GetSafeNormal();

	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		Params.Instigator = OwnerPawn;
	}

	const FVector SpawnLoc = StartLocation + Dir * 60.0f;
	const FRotator SpawnRot = Dir.Rotation();

	AWeapon_Projectile* Proj = GetWorld()->SpawnActor<AWeapon_Projectile>(ProjectileClass, SpawnLoc, SpawnRot, Params);
	if (Proj)
	{
		Proj->Damage = WeaponData->Damage;
		Proj->ExplosionRadius = WeaponData->ExplosionRadius;
		Proj->FuseTime = WeaponData->FuseTime;
		Proj->InstigatorController = GetShooterController();
		Proj->Launch(Dir, WeaponData->ThrowSpeed);
	}

	DrawDebugLine(GetWorld(), SpawnLoc, SpawnLoc + Dir * 300.0f, FColor::Yellow, false, 1.0f);
}
