// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Base.h"
#include "Characters/CombatCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Controller.h"

AWeapon_Base::AWeapon_Base()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	// 根组件：没有它就没法把武器挂到角色的手骨上
	WeaponRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	SetRootComponent(WeaponRoot);

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(WeaponRoot);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetGenerateOverlapEvents(false);
}

void AWeapon_Base::BeginPlay()
{
	Super::BeginPlay();
	AttachToOwnerHand();
}

void AWeapon_Base::AttachToOwnerHand()
{
	ACombatCharacter* OwnerChar = Cast<ACombatCharacter>(GetOwner());
	if (!OwnerChar)
	{
		return;
	}

	// 优先挂骨骼插槽；模型里没有这个插槽（MMD 转出来的常见情况）就退回挂在角色身上，
	// 至少不会出现"武器留在原地"。
	if (USkeletalMeshComponent* OwnerMesh = OwnerChar->GetMesh())
	{
		if (OwnerMesh->GetSkeletalMeshAsset() && AttachSocketName != NAME_None && OwnerMesh->DoesSocketExist(AttachSocketName))
		{
			AttachToComponent(OwnerMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocketName);
			return;
		}
	}

	if (USceneComponent* OwnerRoot = OwnerChar->GetRootComponent())
	{
		AttachToComponent(OwnerRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
}

void AWeapon_Base::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// 攻击间隔计时是所有武器共有的,放在基类里统一累加
	FireCooldownTimer += DeltaTime;
}

AController* AWeapon_Base::GetShooterController() const
{
	if (ACombatCharacter* OwnerChar = Cast<ACombatCharacter>(GetOwner()))
	{
		return OwnerChar->GetController();
	}
	return nullptr;
}
