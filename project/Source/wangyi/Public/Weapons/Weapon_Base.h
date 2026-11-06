// 系统：武器 / 职责：武器基类，定义Fire/StopFire/Reload接口，弹药状态查询，开火间隔计时 / 信号：无 / 方法：Fire, StopFire, Reload, GetCurrentAmmo, GetMagazineSize, IsReloading, Tick, GetShooterController / 依赖：AActor, UWeapon_DataAsset, AController
// 挂载场景：作为所有武器类的基类
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon_Base.generated.h"

class UWeapon_DataAsset;
class AController;
class UStaticMeshComponent;

UCLASS()
class WANGYI_API AWeapon_Base : public AActor
{
	GENERATED_BODY()

public:
	AWeapon_Base();

	// 武器模型的根（原来这个类没有根组件，武器没法挂到角色手上）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	USceneComponent* WeaponRoot;

	// 武器模型：不指定则不可见，保证没有美术资产时也能跑
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	UStaticMeshComponent* WeaponMesh;

	// 挂到持有者骨骼的哪个插槽。
	// MMD 转出来的模型插槽名不一定是 UE 惯例的 hand_r，所以做成可配。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	FName AttachSocketName = TEXT("hand_r");

	// ==== 握持姿态 ====
	// 目标：握把落在手上、枪身顺着小臂走向。
	// 这三个值取决于武器模型自己的轴心与朝向，默认值是按实测包围盒推的
	// （枪 9x135x31cm，长轴 Y，握把在后端；角色 151cm 高）：
	//   缩放 0.75 → 枪长 ~100cm
	//   沿 +Y 平移 60 → 把后端握把挪到手上
	//   Yaw -90 → 让枪的长轴对齐角色前方
	// 用 MJMeshTune 在 PIE 里现场试出正确值后，把数字写回这里。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Grip")
	FVector GripOffset = FVector(50.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Grip")
	FRotator GripRotation = FRotator(0.f, -90.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon|Grip")
	FVector GripScale = FVector(0.75f);

	// 把武器挂到持有者手上（有插槽用插槽，没有就挂在角色身上）
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void AttachToOwnerHand();

	virtual void BeginPlay() override;

	// 武器数据资产(所有武器都有)
	UPROPERTY(EditAnywhere, Category = "Weapon")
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

	virtual void Tick(float DeltaTime) override;

protected:
	// 是否已经成功挂到持有者身上（挂上就不再每帧重试）
	bool bAttachedToOwner = false;

	// 攻击间隔计时(所有武器都有"攻击节奏"),Tick 里累加
	UPROPERTY()
	float FireCooldownTimer = 0.f;

	// 计算开火者(武器持有者的 Controller),供伤害判定用
	AController* GetShooterController() const;
};
