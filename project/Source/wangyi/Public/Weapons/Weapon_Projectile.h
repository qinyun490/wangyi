// 系统：武器 / 职责：投掷物飞行体，抛物线运动，引信计时，引信结束爆炸造成范围伤害并销毁 / 信号：无 / 方法：Launch, Explode / 依赖：AActor, UProjectileMovementComponent, USphereComponent, AController
// 挂载场景：投掷物生成后在世界中飞行
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon_Projectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class AController;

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
