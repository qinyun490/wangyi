// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Projectile.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"

AWeapon_Projectile::AWeapon_Projectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	// 根组件:一个小球体,负责碰撞(让投掷物能反弹)和可见性
	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	CollisionComponent->InitSphereRadius(8.0f);
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionComponent->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
	CollisionComponent->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	RootComponent = CollisionComponent;

	// 运动组件:带重力、可反弹
	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->bShouldBounce = true;
	ProjectileMovement->Bounciness = 0.4f;
	ProjectileMovement->Friction = 0.2f;
	ProjectileMovement->ProjectileGravityScale = 1.0f;
	ProjectileMovement->InitialSpeed = 0.f;
	ProjectileMovement->MaxSpeed = 0.f;
}

void AWeapon_Projectile::Launch(const FVector& Direction, float Speed)
{
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Direction.GetSafeNormal() * Speed;
	}
	// 引信:到时间就爆炸(引信时间在生成后由武器填好)
	GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &AWeapon_Projectile::Explode, FuseTime, false);
}

void AWeapon_Projectile::Explode()
{
	const FVector Center = GetActorLocation();

	// 只有服务器判定范围伤害
	if (HasAuthority())
	{
		TArray<AActor*> IgnoreActors;
		IgnoreActors.Add(this);
		IgnoreActors.Add(GetOwner());

		UGameplayStatics::ApplyRadialDamage(
			GetWorld(),
			Damage,
			Center,
			ExplosionRadius,
			nullptr,
			IgnoreActors,
			this,
			InstigatorController,
			false,                             // 伤害随距离衰减
			ECollisionChannel::ECC_Visibility   // 视线遮挡判定
		);
	}

	DrawDebugSphere(GetWorld(), Center, ExplosionRadius, 16, FColor::Red, false, 2.0f);
	Destroy();
}
