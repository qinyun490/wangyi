// 系统：武器 / 职责：霰弹枪，继承枪械层，重写Fire为多弹丸射线 / 信号：无 / 方法：Fire / 依赖：AWeapon_Shooting
// 挂载场景：霰弹枪蓝图
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Shooting.h"
#include "Weapon_Shotgun.generated.h"

UCLASS(meta=(DisplayName="霰弹武器"))
class WANGYI_API AWeapon_Shotgun : public AWeapon_Shooting
{
	GENERATED_BODY()

public:
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
};
