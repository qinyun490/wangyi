// 系统：武器 / 职责：投掷物武器，不发射射线，生成AWeapon_Projectile飞行体，记录剩余数量 / 信号：无 / 方法：BeginPlay, Fire, GetCurrentAmmo, GetMagazineSize / 依赖：AWeapon_Base, AWeapon_Projectile
// 挂载场景：投掷物武器蓝图
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Throwable.generated.h"

class AWeapon_Projectile;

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
