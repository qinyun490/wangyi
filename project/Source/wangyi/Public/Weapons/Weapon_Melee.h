// 系统：武器 / 职责：近战武器——完整挥砍流程（前摇 → 扇形判定 → 判定帧 → 后摇），无弹药无换弹 / 信号：无 / 方法：Fire, Tick, ResolveSwing, GatherCandidates / 依赖：AWeapon_Base, UWeapon_DataAsset, FPointDamageEvent
// 挂载场景：怪物近战武器蓝图（基础型的剑、强力型的长剑/巨剑）
#pragma once

#include "CoreMinimal.h"
#include "Weapons/Weapon_Base.h"
#include "Weapon_Melee.generated.h"

/** 挥砍阶段 */
UENUM(BlueprintType)
enum class EMeleeSwingPhase : uint8
{
	Idle     UMETA(DisplayName = "待机"),
	Windup   UMETA(DisplayName = "前摇"),
	Strike   UMETA(DisplayName = "判定帧"),
	Recovery UMETA(DisplayName = "后摇")
};

/**
 * 近战武器。
 *
 * 一次挥砍的时间线：
 *   Fire() → 前摇(MeleeWindupTime，判定尚未生效，给对方反应窗口)
 *          → 判定帧：以持用者为圆心、朝挥砍方向做扇形范围检测
 *          → 后摇(MeleeRecoveryTime，不能再次行动)
 *          → 回到待机
 *
 * 部位判定：对扇形内的每个目标，从圆心朝"由高到低"多个采样高度各打一条射线，取最先命中的。
 * 这样"砍到头"才可能发生，而不是永远命中躯干中心。
 */
UCLASS(meta=(DisplayName="近战武器"))
class WANGYI_API AWeapon_Melee : public AWeapon_Base
{
	GENERATED_BODY()

public:
	AWeapon_Melee();

	virtual void Fire(FVector StartLocation, FVector AimDirection) override;
	virtual void Tick(float DeltaTime) override;

	// 当前挥砍阶段（供 AI/动画读取）
	UPROPERTY(BlueprintReadOnly, Category = "Melee")
	EMeleeSwingPhase SwingPhase = EMeleeSwingPhase::Idle;

	// 是否正在挥砍（含后摇）：AI 用它避免打断自己的动作
	UFUNCTION(BlueprintPure, Category = "Melee")
	bool IsSwinging() const { return SwingPhase != EMeleeSwingPhase::Idle; }

	// 扇形判定的高度采样层数：层数越多越容易命中头/腿，而不是永远打躯干
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "1", ClampMax = "8"))
	int32 ArcSampleLayers = 4;

	// 判定帧时长（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee", meta = (ClampMin = "0.01"))
	float StrikeDuration = 0.1f;

protected:
	// 判定帧生效：做扇形检测并结算伤害
	void ResolveSwing();

	// 朝目标由高到低采样若干高度，取最先命中的那条
	bool TraceBestPart(UWorld* World, const FVector& Origin, AActor* Target, const FCollisionQueryParams& Params, FHitResult& OutHit) const;

	// 本次挥砍的方向与起点
	FVector PendingDirection = FVector::ForwardVector;
	FVector PendingOrigin = FVector::ZeroVector;

	// 当前阶段已计时
	float PhaseTimer = 0.f;
};
