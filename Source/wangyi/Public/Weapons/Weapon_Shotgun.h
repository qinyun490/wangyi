// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Shooting.h"
#include "Weapon_Shotgun.generated.h"

/**
 * 霰弹枪:继承枪械层,只重写 Fire 把单发射线改成多弹丸。
 */
UCLASS(meta=(DisplayName="霰弹武器"))
class WANGYI_API AWeapon_Shotgun : public AWeapon_Shooting
{
	GENERATED_BODY()

public:
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
};
