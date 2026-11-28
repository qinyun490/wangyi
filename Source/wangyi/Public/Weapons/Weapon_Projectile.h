// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon_Projectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class AController;

/**
 * 投掷物飞行体:由 AWeapon_Throwable 生成,带抛物线运动和引信计时。
 * 引信结束后 Explode() 造成范围伤害并销毁。
 */
UCLASS(meta=(DisplayName="武器投射物"))
class WANGYI_API AWeapon_Projectile : public AActor
{
	GENERATED_BODY()

public:
	AWeapon_Projectile();

	// 投掷者(用于伤害归属)
	UPROPERTY()
	AController* InstigatorController;

	// 伤害 / 爆炸半径 / 引信时间(由投掷武器生成后填好)
	UPROPERTY()
	float Damage = 0.f;

	UPROPERTY()
	float ExplosionRadius = 300.f;

	UPROPERTY()
	float FuseTime = 3.f;

	// 碰撞体(作根组件,让飞行体能被看见、能反弹)
	UPROPERTY(VisibleAnywhere, Category="组件", meta=(DisplayName="碰撞组件"))
	USphereComponent* CollisionComponent;

	// 运动组件:提供初速度、重力、反弹
	UPROPERTY(VisibleAnywhere, Category="移动", meta=(DisplayName="投射物移动组件"))
	UProjectileMovementComponent* ProjectileMovement;

	// 发射:给定方向和初速度,并启动引信计时
	void Launch(const FVector& Direction, float Speed);

	// 爆炸:范围伤害 + 销毁(服务器上造成伤害)
	void Explode();

private:
	FTimerHandle FuseTimerHandle;
};
