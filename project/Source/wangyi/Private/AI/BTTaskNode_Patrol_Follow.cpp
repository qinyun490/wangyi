// 系统：AI / 职责：编队跟随的纯函数（稳定方向选择 + 队位目标点计算）——从 BTTaskNode_Patrol.cpp 拆出 / 信号：无 / 方法：ComputeFollowDirection, ComputeFollowTarget / 依赖：UBTTaskNode_Patrol
// 挂载场景：由 UBTTaskNode_Patrol::TickTask 的模式 -1 调用；拆出原因：原文件加完仪表与风控后超过 400 行（闸门 3b）

#include "AI/BTTaskNode_Patrol.h"


// ==== 跟随方向选择（2026-12-07 治"巡逻队原地转圈"）====
bool UBTTaskNode_Patrol::ComputeFollowDirection(const FVector& LeaderVelocity, const FVector& LeaderLocation,
	const FVector& LeaderNextPatrolPoint, bool bHasNextPatrolPoint, FVector& OutDirection)
{
	// ① 领队速度方向：人在走的时候最稳 —— 速度方向不随"转身"变化
	if (LeaderVelocity.Size2D() >= FollowMinLeaderSpeed)
	{
		OutDirection = LeaderVelocity.GetSafeNormal2D();
		if (!OutDirection.IsNearlyZero())
		{
			return true;
		}
	}

	// ② 路线方向：下一个路点是固定的，领队原地转身也不会让目标点绕着它画圆
	if (bHasNextPatrolPoint)
	{
		OutDirection = (LeaderNextPatrolPoint - LeaderLocation).GetSafeNormal2D();
		if (!OutDirection.IsNearlyZero())
		{
			return true;
		}
	}

	// ③ 站着不动又没有下一路点 → 没有稳定方向可用，调用方应当原地待命
	OutDirection = FVector::ZeroVector;
	return false;
}

FVector UBTTaskNode_Patrol::ComputeFollowTarget(const FVector& LeaderLocation, const FVector& Direction, int32 Slot)
{
	return LeaderLocation - Direction * (FollowSpacing * FMath::Max(0, Slot));
}
