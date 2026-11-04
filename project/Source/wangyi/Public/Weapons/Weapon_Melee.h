// 系统：武器 / 职责：近战武器，无弹药无换弹，靠冷却控制挥砍节奏，球体扫掠判定 / 信号：无 / 方法：Fire, SFire / 依赖：AWeapon_Base
// 挂载场景：近战武器蓝图
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Melee.generated.h"

UCLASS()
class WANGYI_API AWeapon_Melee : public AWeapon_Base
{
	GENERATED_BODY()

public:
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
	void SFire(FVector StartLocation, FVector AimDirection);
};
