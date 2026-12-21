// 系统：AI / 职责：侦察型怪物——营地内沿路径快速巡逻；发现玩家后射出信号箭吸引大范围怪物到落点，随后快速突进并用近战攻击（L0 2026-12-16：远程型用弩、其余四型含侦察型用近战） / 信号：OnSignalArrowFired / 方法：构造函数设默认数值, FireSignalArrow / 依赖：AMJEnemyBase, AMJPatrolRoute
// 挂载场景：由资源点驻军刷出，沿营地内的 MJPatrolRoute 巡逻
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Scout.generated.h"

/** 侦察型：视力 1700 听力 1300，移速最快；信号箭是它的核心价值 */
UCLASS()
class WANGYI_API AMJEnemy_Scout : public AMJEnemyBase
{
	GENERATED_BODY()

public:
	AMJEnemy_Scout();

	// 信号箭吸引半径（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Scout", meta = (ClampMin = "0"))
	float SignalRadius = 4000.f;

	// 射完信号箭后突进的移速倍率（需求："射完后快速朝玩家移动并攻击"）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Scout", meta = (ClampMin = "1"))
	float ChargeSpeedMultiplier = 1.5f;

	// 突进的**独立上限**（厘米/秒）。为什么需要：基类常规移速上限（默认 500）会把"500×1.5"夹回 500，
	// 等于把"射完突进"整条设计抹平；突进单独给一个更高的天花板（默认 650），
	// 让这条设计看得见，同时**仍低于玩家冲刺速度（950）**，不违背"怪物别太快"的口径。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Scout", meta = (ClampMin = "0"))
	float ChargeSpeedCap = 650.f;

	// 是否已经突进过（2026-12-07）：**幂等锁存**。原来虽然靠 bHasSpottedPlayer 的一次性锁存挡住了
	// 反复累乘，但只要以后有人重置那个标记（或换一条触发路径），`*=` 就会把移速越叠越高。
	// 这里自己记住"突进只做一次"，反复触发也改不动速度。
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Scout")
	bool bCharged = false;

	/** 突进后的目标速度（纯函数，便于测试/日志）：基础 × 倍率，但**永远不越过移速上限** */
	UFUNCTION(BlueprintPure, Category = "Enemy|Scout")
	static float ComputeChargeSpeed(float BaseSpeed, float Multiplier, float Cap);

	// 射一发信号箭，返回落点；无人可射时返回 false
	UFUNCTION(BlueprintCallable, Category = "Enemy|Scout")
	bool FireSignalArrow(const FVector& TargetLocation);

	// 事件：信号箭落地（蓝图接表现，同时由仇恨系统广播吸引）
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Scout")
	void OnSignalArrowFired(const FVector& ImpactLocation);

	// 发现玩家的那一帧：先射信号箭，再加速突进
	virtual void TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted) override;
};
