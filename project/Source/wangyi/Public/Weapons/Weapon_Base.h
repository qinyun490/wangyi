// 系统：武器 / 职责：武器基类，定义Fire/StopFire/Reload接口，弹药状态查询，开火间隔计时 / 信号：无 / 方法：Fire, StopFire, Reload, GetCurrentAmmo, GetMagazineSize, IsReloading, Tick, GetShooterController / 依赖：AActor, UWeapon_DataAsset, AController
// 挂载场景：作为所有武器类的基类
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon_Base.generated.h"

class UWeapon_DataAsset;
class AController;

UCLASS(meta=(DisplayName="武器基类"))
class WANGYI_API AWeapon_Base : public AActor
{
	GENERATED_BODY()

public:
	AWeapon_Base();

	// 武器数据资产(所有武器都有)
	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="武器参数"))
	UWeapon_DataAsset* WeaponData;

	// 持有者造成的伤害倍率。强力型的"巨量伤害"用它实现——
	// 直接改 WeaponData 会影响所有持有同一份资产的怪，所以倍率放在武器实例上。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon", meta = (ClampMin = "0"))
	float DamageMultiplier = 1.0f;

	// 让下一发无视冷却。远程型的"发现玩家立刻射一发"用它，
	// 不必去动射速配置（FireCooldownTimer 语义是"距上次开火过了多久"，设大即视为已就绪）。
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void ReadyNextShotImmediately() { FireCooldownTimer = 1.0e9f; }

	// 攻击/使用:由具体武器类实现(单发/霰弹/近战/投掷)。
	// 注意:UE 反射不允许 UCLASS 里有纯虚函数(= 0),用 PURE_VIRTUAL 达到"抽象"效果。
	virtual void Fire(FVector StartLocation, FVector AimDirection) PURE_VIRTUAL(AWeapon_Base::Fire, );
	// 可选接口:有默认空实现,枪械层重写;近战/投掷物不实现就什么都不做
	virtual void StopFire() {}
	virtual void Reload() {}
	
	// 状态查询(供 HUD/AI 用),枪械/投掷物重写,非枪械返回默认值
	virtual int32 GetCurrentAmmo() const { return 0; }
	virtual int32 GetMagazineSize() const { return 0; }
	virtual bool IsReloading() const { return false; }

	// 是否需要弹药。枪械覆写为 true；近战/投掷物不需要。
	// 行为树的开火任务据此跳过弹药与换弹检查——近战的 GetCurrentAmmo() 恒为 0（基类默认值），
	// 不做这个区分的话，近战型怪会一直卡在"没子弹 → 换弹 → 返回"，永远轮不到 Fire。
	virtual bool UsesAmmo() const { return false; }

	// 是不是"远程武器"。玩家按住右键要进入瞄准状态，前提就是手里这把算远程。
	// 默认 false；AWeapon_Shooting 及其子类（含霰弹枪）覆写成 true，近战/投掷物保持 false。
	// 为什么按武器类判定、而不是按 WeaponData->bCanAimDownSights：
	//   那是"这一份数据允不允许开镜"的开关，而玩家侧的武器目前根本没有数据资产
	//   （演示武器是运行时造的），按开关判定会导致永远开不了镜。
	//   需求口径是"手持远程武器"——那是类的属性。
	virtual bool IsRangedWeapon() const { return false; }

	// 进入/退出瞄准姿态。基类空实现（近战、投掷物对瞄准没有反应）；
	// 枪械层覆写成"收紧扩散"。由玩家角色的瞄准状态机调用，武器自己不需要知道相机怎么动。
	virtual void AimDownSights() {}
	virtual void StopAimDownSights() {}

	virtual void Tick(float DeltaTime) override;

protected:
	// 攻击间隔计时(所有武器都有"攻击节奏"),Tick 里累加
	UPROPERTY()
	float FireCooldownTimer = 0.f;

	// 计算开火者(武器持有者的 Controller),供伤害判定用
	AController* GetShooterController() const;
};