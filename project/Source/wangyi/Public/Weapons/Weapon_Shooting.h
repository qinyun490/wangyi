// 系统：武器 / 职责：枪械基类，加入弹药、换弹、扩散、连发等枪械专属状态 / 信号：无 / 方法：BeginPlay, Tick, Fire, StopFire, Reload, GetCurrentAmmo, GetMagazineSize, IsReloading, AimDownSights, GetLifetimeReplicatedProps, OnRep_Ammo / 依赖：AWeapon_Base
// 挂载场景：枪械蓝图基类
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Shooting.generated.h"

UCLASS()
class WANGYI_API AWeapon_Shooting : public AWeapon_Base
{
	GENERATED_BODY()

public:
	// 当前弹药(复制给客户端,驱动 HUD 与 AI 判断)
	UPROPERTY(ReplicatedUsing = OnRep_Ammo)
	int32 CurrentAmmo = 0;

	// 是否正在换弹(被 AI 行为树访问,保持 public)
	UPROPERTY()
	bool bIsReloading = false;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	// 单发射线的默认开火逻辑
	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
	virtual void StopFire() override;
	virtual void Reload() override;

	virtual int32 GetCurrentAmmo() const override { return CurrentAmmo; }
	virtual int32 GetMagazineSize() const override;
	virtual bool IsReloading() const override { return bIsReloading; }

	// 枪械需要弹药（行为树据此决定要不要做弹药/换弹检查）
	virtual bool UsesAmmo() const override { return true; }

	virtual void AimDownSights();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	void OnRep_Ammo();

protected:
	// 换弹进度计时
	UPROPERTY()
	float ReloadTimer = 0.f;

	// 当前扩散(度)
	UPROPERTY()
	float CurrentSpread = 0.f;

	// 是否正在开火(按住扳机)
	UPROPERTY()
	bool bIsFiring = false;

	// 是否允许开火(单发武器开一枪后置 false,松扳机恢复)
	UPROPERTY()
	bool bIsAttacking = true;
};
