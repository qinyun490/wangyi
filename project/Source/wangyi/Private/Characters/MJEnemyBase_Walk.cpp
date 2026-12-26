// 系统：AI / 职责：巡逻队五型怪行走循环动画（单节点）——起播、攻击后恢复、按实际位移配速 / 信号：无 / 方法：StartWalkAnimation, RestoreWalkAnimation, UpdateWalkAnimationRate / 依赖：AMJEnemyBase, UAnimSequence, USkeletalMeshComponent

#include "Characters/MJEnemyBase.h"

#include "AI/RuinsSquadDiag.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace
{
	// 守卫的行走动画在 145cm/s 时按 1 倍速播（RuinsPatrolGuard.cpp:276）；
	// 巡逻队沿用同一配速基准，再由实际位移算出当前应有的倍率。
	constexpr float WalkSpeedPerRate = 145.f;
}

void AMJEnemyBase::StartWalkAnimation()
{
	if (GRuinsNoAnim > 0) { return; }   // 分诊：不播动画

	if (WalkAnimation && GetMesh())
	{
		USkeletalMeshComponent* BodyMesh = GetMesh();
		BodyMesh->PlayAnimation(WalkAnimation, true);
		// 2026-12-23 个体差异：随机起始相位 + 微调播放速率，避免整队同一步态像"一只怪"
		const float AnimLen = WalkAnimation->GetPlayLength();
		if (AnimLen > 0.f)
		{
			BodyMesh->SetPosition(FMath::FRandRange(0.f, AnimLen), false);
		}
		WalkBaseRate = FMath::FRandRange(0.88f, 1.14f);
		BodyMesh->SetPlayRate(WalkBaseRate);
		WalkSpeedEstimate = 0.f;
		WalkSampleTime = -1.0;
	}
}

void AMJEnemyBase::RestoreWalkAnimation()
{
	// 死亡中不回到行走循环，否则"尸体"会重新走起来
	if (IsDying())
	{
		return;
	}
	StartWalkAnimation();
}

void AMJEnemyBase::UpdateWalkAnimationRate(float DeltaSeconds)
{
	if (GRuinsNoAnim > 0 || !WalkAnimation) { return; }
	USkeletalMeshComponent* BodyMesh = GetMesh();
	UAnimSingleNodeInstance* Single = BodyMesh ? BodyMesh->GetSingleNodeInstance() : nullptr;
	// 攻击/死亡等单节点动画正在播时，不覆盖它们的速率。
	if (!Single || Single->GetCurrentAsset() != WalkAnimation) { return; }

	// 调度器直驱用 SetActorLocationAndRotation 搬 Actor，CharacterMovement 已关、GetVelocity() 恒为 0；
	// 因此用实际位移测速。按 20Hz 的行进节拍取样，0.15s 滑窗避免一帧一动造成速率抖动。
	const FVector Location = GetActorLocation();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (WalkSampleTime < 0.0)
	{
		WalkSampleLocation = Location;
		WalkSampleTime = Now;
	}
	else if (Now - WalkSampleTime >= 0.15)
	{
		WalkSpeedEstimate = FVector::Dist2D(Location, WalkSampleLocation)
			/ FMath::Max(0.01, Now - WalkSampleTime);
		WalkSampleLocation = Location;
		WalkSampleTime = Now;
	}

	// 战斗交回 BT 后 CharacterMovement 正常产出速度，直接用它，不靠位移采样。
	const float Speed = IsSchedulerDriven() ? WalkSpeedEstimate : GetVelocity().Size2D();
	const float Rate = Speed > 5.f
		? WalkBaseRate * FMath::Clamp(Speed / WalkSpeedPerRate, 0.5f, 3.5f)
		: WalkBaseRate;
	BodyMesh->SetPlayRate(Rate);
}
