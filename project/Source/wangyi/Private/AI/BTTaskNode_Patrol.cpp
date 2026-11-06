// 系统：AI / 职责：行为树任务节点，巡逻——有巡逻路线就沿路线行进（巡逻队），没有就随机找可达点游荡 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AMJPatrolRoute
// 挂载场景：BT_MJEnemy 的兜底分支

#include "AI/BTTaskNode_Patrol.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "Gameplay/MJPatrolRoute.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** 每实例内存：沿路线行进时的当前目标点 */
	struct FBTPatrolTaskMemory
	{
		FVector CurrentTarget = FVector::ZeroVector;
		bool bHasTarget = false;
	};
}

UBTTaskNode_Patrol::UBTTaskNode_Patrol()
{
	NodeName = TEXT("MJ Patrol");
	bNotifyTick = true;
}

uint16 UBTTaskNode_Patrol::GetInstanceMemorySize() const
{
	return sizeof(FBTPatrolTaskMemory);
}

void UBTTaskNode_Patrol::InitializeMemory(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTMemoryInit::Type InitType) const
{
	Super::InitializeMemory(OwnerComp, NodeMemory, InitType);

	if (FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory))
	{
		Memory->CurrentTarget = FVector::ZeroVector;
		Memory->bHasTarget = false;
	}
}

EBTNodeResult::Type UBTTaskNode_Patrol::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);

	// 模式 1：被刷怪器指派了巡逻路线 → 交给 TickTask 沿路推进
	if (Character && Character->GetPatrolRoute())
	{
		if (FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory))
		{
			Memory->bHasTarget = false;
		}
		return EBTNodeResult::InProgress;
	}

	// 模式 2：普通怪随机游荡
	FVector RandomPoint;
	const bool bFound = UNavigationSystemV1::K2_GetRandomReachablePointInRadius(
		AIPawn, AIPawn->GetActorLocation(), RandomPoint, PatrolRadius);

	if (!bFound) return EBTNodeResult::Failed;

	const EPathFollowingRequestResult::Type MoveResult =
		AIController->MoveToLocation(RandomPoint, AcceptanceRadius);

	if (MoveResult == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		return EBTNodeResult::Succeeded;
	}

	if (MoveResult == EPathFollowingRequestResult::Failed)
	{
		return EBTNodeResult::Failed;
	}
	return EBTNodeResult::InProgress;
}

void UBTTaskNode_Patrol::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	AMJPatrolRoute* Route = Character ? Character->GetPatrolRoute() : nullptr;

	// ---- 模式 1：沿巡逻路线推进 ----
	if (Route)
	{
		const FVector Location = AIPawn->GetActorLocation();

		// 走到出口就算走完：返回成功，剩下的交给刷怪器清理
		if (Route->IsAtOrPastExit(Location))
		{
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
			return;
		}

		FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory);
		const float RouteLength = Route->GetRouteLength();
		const float Along = Route->GetDistanceAlongRoute(Location);

		// 只有"已经走到当前目标附近"或"还没定过目标"时才把目标往前推，
		// 避免每帧重下移动指令把寻路打回原点
		const bool bNeedNewTarget = !Memory || !Memory->bHasTarget ||
			FVector::DistSquared(Location, Memory->CurrentTarget) <= FMath::Square(AcceptanceRadius * 2.f);

		if (bNeedNewTarget)
		{
			const FVector NewTarget = Route->GetLocationAtDistance(FMath::Min(Along + RouteLookAhead, RouteLength));
			if (Memory)
			{
				Memory->CurrentTarget = NewTarget;
				Memory->bHasTarget = true;
			}
			AIController->MoveToLocation(NewTarget, AcceptanceRadius);
		}
		return;
	}

	// ---- 模式 2：随机游荡，走完就结束 ----
	if (AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}
