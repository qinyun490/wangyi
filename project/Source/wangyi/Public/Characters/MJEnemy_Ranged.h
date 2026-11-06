// 系统：AI / 职责：远程型怪物——巡逻队与资源点驻军中数量较多，拿弩，可视距离远但听力差，发现玩家立刻射一发后进入装填射击循环 / 信号：无 / 方法：构造函数设默认数值, ShouldFireOnSight / 依赖：AMJEnemyBase
// 挂载场景：由巡逻队 / 资源点驻军刷出
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Ranged.generated.h"

/** 远程型：视力 1800 听力 300，首发不等冷却、之后按装填节奏打 */
UCLASS()
class WANGYI_API AMJEnemy_Ranged : public AMJEnemyBase
{
	GENERATED_BODY()

public:
	AMJEnemy_Ranged();

	// 发现玩家后的第一发是否无视冷却立刻射出（需求："立刻发射一发箭矢然后开始装填射击"）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Ranged")
	bool bFireFirstShotImmediately = true;

	// 发现玩家的那一帧：清掉武器冷却，让这一发立刻射出去
	virtual void TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted) override;
};
