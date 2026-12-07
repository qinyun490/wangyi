// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Melee.generated.h"

/**
 * 近战武器:无弹药、无换弹,靠冷却(射速)控制挥砍节奏。
 * 用一次球体扫掠做判定,命中前方 MaxRange 内、MeleeRadius 范围内的目标。
 */
UCLASS(meta=(DisplayName="近战武器"))
class WANGYI_API AWeapon_Melee : public AWeapon_Base
{
	GENERATED_BODY()

public:
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
    void TraceSwing(FVector StartLocation, FVector AimDirection);
	void SFire(FVector StartLocation, FVector AimDirection);
};
