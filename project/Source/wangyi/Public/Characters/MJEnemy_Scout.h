// 系统：AI / 职责：侦察型怪物——营地内沿路径快速巡逻，弓箭与匕首；发现玩家后射出信号箭吸引大范围怪物到落点，随后快速突进攻击 / 信号：OnSignalArrowFired / 方法：构造函数设默认数值, FireSignalArrow / 依赖：AMJEnemyBase, AMJPatrolRoute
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

	// 射一发信号箭，返回落点；无人可射时返回 false
	UFUNCTION(BlueprintCallable, Category = "Enemy|Scout")
	bool FireSignalArrow(const FVector& TargetLocation);

	// 事件：信号箭落地（蓝图接表现，同时由仇恨系统广播吸引）
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Scout")
	void OnSignalArrowFired(const FVector& ImpactLocation);

	// 发现玩家的那一帧：先射信号箭，再加速突进
	virtual void TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted) override;
};
