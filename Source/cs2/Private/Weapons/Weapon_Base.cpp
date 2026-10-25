// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Base.h"
#include "Characters/CsCharacter.h"
#include "GameFramework/Controller.h"

AWeapon_Base::AWeapon_Base()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
}

void AWeapon_Base::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// 攻击间隔计时是所有武器共有的,放在基类里统一累加
	FireCooldownTimer += DeltaTime;
}

AController* AWeapon_Base::GetShooterController() const
{
	if (ACsCharacter* OwnerChar = Cast<ACsCharacter>(GetOwner()))
	{
		return OwnerChar->GetController();
	}
	return nullptr;
}
