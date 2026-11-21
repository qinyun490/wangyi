// 系统：角色 / 职责：玩家角色的瞄准（ADS）状态机——进入/退出瞄准、切相机档位、通知武器收紧扩散 / 信号：无 / 方法：Tick, CanAim, SetAiming, ApplyAimCamera / 依赖：AMyCharacter, UMJGameConfigData, USpringArmComponent, UCameraComponent, AWeapon_Base
// 挂载场景：随 AMyCharacter 一起编译；本文件是它的一个模块（宿主文件名 + 下划线 + 模块名，通用规范 §3.2）
//
// 为什么单独一个文件：宿主 MyCharacter.cpp 加上这段会超过 §4.10 的 400 行上限（闸门会 FAIL）。
// 仓库里已有同样做法的先例：InventoryComponent_Ops.cpp / InventoryComponent_Grid.cpp。
// 这段整体只服务"瞄准"一件事，边界清楚。

#include "MyCharacter.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Systems/MJGameConfigData.h"
#include "Weapons/Weapon_Base.h"

void AMyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 瞄准期间条件变了（武器被换掉、血被扣到 0、背包被打开）就自动退出，
	// 免得卡在"贴着镜却打不了"的姿态里。这是兜底，主动退出走 SetAiming(false)。
	if (bIsAiming && !CanAim())
	{
		SetAiming(false);
	}
}

// ==== 瞄准（ADS）====

bool AMyCharacter::CanAim() const
{
	if (bInventoryOpen || Health <= 0.f)
	{
		return false;
	}
	// 需求口径："手持远程武器"才进入瞄准。判据在武器类上（AWeapon_Melee / 投掷物返回 false）
	return IsValid(CurrentWeapon) && CurrentWeapon->IsRangedWeapon();
}

void AMyCharacter::SetAiming(bool bNewAiming)
{
	// 想进入 → 条件不满足就直接拒绝；想退出 → 永远放行
	if (bNewAiming && !CanAim())
	{
		return;
	}
	if (bIsAiming == bNewAiming)
	{
		return;
	}

	bIsAiming = bNewAiming;

	ApplyAimCamera();

	// 武器侧：瞄准时收紧扩散。近战/投掷物的 AimDownSights 是空实现，调用无副作用。
	if (IsValid(CurrentWeapon))
	{
		if (bIsAiming)
		{
			CurrentWeapon->AimDownSights();
		}
		else
		{
			CurrentWeapon->StopAimDownSights();
		}
	}

	// 蓝图钩子：姿态切换的表现（动画、准星、音效）在蓝图里接
	if (bIsAiming)
	{
		OnAimStart();
	}
	else
	{
		OnAimEnd();
	}
}

void AMyCharacter::ApplyAimCamera()
{
	// 数值进配置表（§6.1 魔法数字进表）；取不到配置资产时用一组兜底值，
	// 保证"按了右键有反应"，不会因为没配资产就变成点了没动静。
	float ArmLength = bIsAiming ? 160.f : DefaultArmLength;
	float FOV = bIsAiming ? 55.f : DefaultFOV;

	if (const UMJGameConfigData* Config = GameConfigData.LoadSynchronous())
	{
		if (bIsAiming)
		{
			ArmLength = Config->AimArmLength;
			FOV = Config->AimFOV;
		}
	}

	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = ArmLength;
	}
	if (FollowCamera)
	{
		FollowCamera->FieldOfView = FOV;
	}
}
