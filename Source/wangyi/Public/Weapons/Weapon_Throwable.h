// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Throwable.generated.h"

class AWeapon_Projectile;

/**
 * 投掷物武器(手雷/闪光/烟):继承最小基类,不发射射线,生成 AWeapon_Projectile 飞行体。
 * 用自身 ThrowCount 记录剩余数量,复用 WeaponData->MagazineSize 当最大携带数。
 */
UCLASS(meta=(DisplayName="投掷武器"))
class WANGYI_API AWeapon_Throwable : public AWeapon_Base
{
	GENERATED_BODY()

public:
	AWeapon_Throwable();

	// 要生成的飞行物类(默认 AWeapon_Projectile,可建蓝图子类做不同手雷)
	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="投射物类"))
	TSubclassOf<AWeapon_Projectile> ProjectileClass;

	virtual void BeginPlay() override;
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;

	// 投掷物也有"剩余数量 / 最大携带数",供 HUD 显示
	virtual int32 GetCurrentAmmo() const override;
	virtual int32 GetMagazineSize() const override;

protected:
	// 还剩几颗
	UPROPERTY()
	int32 ThrowCount = 0;
};
