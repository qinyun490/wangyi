// 系统：AI / 职责：行为树任务节点，巡逻——有巡逻路线就沿路线行进（巡逻队），没有就随机找可达点游荡 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AMJPatrolRoute
// 挂载场景：BT_MJEnemy 的兜底分支（战斗/警戒都不成立时走这里）
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_Patrol.generated.h"

/**
 * 巡逻任务，两种模式二选一：
 *   1. 敌人被 MJPatrolSquadSpawner 指定了巡逻路线 → 沿路线推进，走到出口返回成功（由刷怪器清掉）；
 *   2. 没有路线（普通怪）→ 以当前位置为中心随机找可达点走过去。
 *
 * 注意：BT 节点是同一棵树的多个敌人共享的，"当前目标点"必须放每实例内存，
 * 写成成员变量会让所有怪互相串目标。
 */
UCLASS(meta=(DisplayName="选择巡逻目的地"))
class WANGYI_API UBTTaskNode_Patrol : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTaskNode_Patrol();

	// ==== 跟随方向选择（2026-12-07 治"巡逻队原地转圈"）====
	// 原来跟随目标点用的是**领队的前向向量**（Leader->GetActorForwardVector()）：
	// 领队只要原地转身（寻路失败时 AI 仍在转、或朝目标旋转），目标点就绕着它画圆，
	// 跟随者跟着绕圈 —— 真机表现就是"巡逻队在原地转圈"。
	// 改成"稳定方向"，按优先级取：
	//   ① 领队速度方向（速度 >= FollowMinLeaderSpeed 时最稳：人在走，方向不会因为转身而跳）；
	//   ② 路线方向（领队的下一个路点 - 领队位置：路点是固定的，不随转身变化）；
	//   ③ 两者都拿不到（站着不动且没有下一路点）→ 返回 false，调用方直接原地待命。
	// 纯函数、不依赖世界，便于回归测试（Wangyi.AI.PatrolFollow）。
	static bool ComputeFollowDirection(const FVector& LeaderVelocity, const FVector& LeaderLocation,
		const FVector& LeaderNextPatrolPoint, bool bHasNextPatrolPoint, FVector& OutDirection);

	// 纯函数：跟随目标点 = 领队位置 - 稳定方向 ×（间距 × 排位）
	static FVector ComputeFollowTarget(const FVector& LeaderLocation, const FVector& Direction, int32 Slot);

	// 跟随间距（厘米）：排位 1 紧跟领队，2/3… 依次往后成一条纵队
	static constexpr float FollowSpacing = 180.f;

	// 算作"领队在移动"的最小速度（厘米/秒）：低于它就不用速度方向，改用路线方向
	static constexpr float FollowMinLeaderSpeed = 50.f;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual uint16 GetInstanceMemorySize() const override;
	virtual void InitializeMemory(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTMemoryInit::Type InitType) const override;

	/** 以当前位置为中心,随机找一个可达点的搜索半径 */
	UPROPERTY(EditAnywhere, Category = "Patrol", meta = (DisplayName = "巡逻半径"))
	float PatrolRadius = 200.0f;

	/** 距目标点多近算"到了" */
	UPROPERTY(EditAnywhere, Category = "Patrol", meta = (DisplayName = "到达半径"))
	float AcceptanceRadius = 100.0f;

	/** 沿路线行进时，每次把目标点往前推多远（厘米）。太小会频繁重下移动指令，太大容易切角穿墙 */
	UPROPERTY(EditAnywhere, Category = "Patrol", meta = (DisplayName = "路线前瞻距离", ClampMin = "50"))
	float RouteLookAhead = 600.0f;
};
