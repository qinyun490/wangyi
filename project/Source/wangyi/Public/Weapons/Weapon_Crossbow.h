// 系统：武器 / 职责：远程怪物用的弩——复用 AWeapon_Shooting 的弹道/伤害/弹药链，运行时补一份弩数据资产并挂 SM_探路手弩 视觉 / 信号：无 / 方法：BeginPlay, AttachToOwnerHand / 依赖：AWeapon_Shooting, UWeapon_DataAsset, UStaticMeshComponent, USkeletalMeshComponent
// 挂载场景：AMJEnemy_Ranged 的 CurrentWeapon（AMJEnemyBase::ApplyTypeLoadout 指定 WeaponClass）
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Shooting.h"
#include "Weapon_Crossbow.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;

/**
 * 探路手弩（怪物侧）。
 * 玩家侧的弩是 ARuinsMapCharacter 的 HandWeapon 静态网格 + 自写射线，不是 AWeapon_* 类；
 * 怪物侧要能直接走 BTTaskNode_Fire 的开火/弹药/换弹链，所以用已有远程武器基类 AWeapon_Shooting
 * 承接受击与弹道，运行时补一份 UWeapon_DataAsset（伤害 30 / 弹匣 60 / 射程 30m），
 * 视觉用同一张 /Game/物品/武器/模型/SM_探路手弩 网格并挂到怪物 hand_r 骨骼上。
 */
UCLASS(meta=(DisplayName="探路手弩（怪物）"))
class WANGYI_API AWeapon_Crossbow : public AWeapon_Shooting
{
	GENERATED_BODY()

public:
	AWeapon_Crossbow();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "武器")
	TObjectPtr<UStaticMeshComponent> BowMesh;

	virtual void BeginPlay() override;

	/** 把弩挂到持有者的 hand_r 骨骼上（沿用玩家 SetWeaponGrip 的握持变换）；骨骼/插槽缺失时保持原位 */
	void AttachToOwnerHand(USkeletalMeshComponent* OwnerMesh, FName SocketName);
};
