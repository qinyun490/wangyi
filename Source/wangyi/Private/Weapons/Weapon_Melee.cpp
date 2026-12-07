// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "CollisionShape.h"
#include "DrawDebugHelpers.h"

void AWeapon_Melee::Fire(FVector StartLocation, FVector AimDirection)
{
	if (!WeaponData) return;
	// 近战没有弹药/换弹,只用冷却限制挥砍速度(RateOfFire = 每秒挥砍次数)
	if (FireCooldownTimer < 1.0f / WeaponData->RateOfFire) return;

    TraceSwing(StartLocation,AimDirection);
}

void AWeapon_Melee::TraceSwing(FVector StartLocation, FVector AimDirection)
{
    if (!WeaponData) return;
    FireCooldownTimer = 0.f;

	const FVector Start = StartLocation;
	const FVector End = Start + AimDirection.GetSafeNormal() * WeaponData->MaxRange;

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(GetOwner());

	// 球体扫掠:给近战一个"挥砍扇形"的宽度,比单条射线更好命中
	FCollisionShape SweepShape = FCollisionShape::MakeSphere(WeaponData->MeleeRadius);

	if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECollisionChannel::ECC_Pawn, SweepShape, Params))
	{
		if (AActor* HitActor = Hit.GetActor())
		{
			HitActor->TakeDamage(WeaponData->Damage, FDamageEvent(), GetShooterController(), this);
		}
	}

	DrawDebugLine(GetWorld(), Start, End, FColor::Green, false, 0.5f);
}

void AWeapon_Melee::SFire(FVector StartLocation, FVector AimDirection)
{
	
}
