// 系统：AI / 职责：行为树任务节点，巡逻——有巡逻路线就沿路线行进（巡逻队），没有就随机找可达点游荡 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AMJPatrolRoute
// 挂载场景：BT_MJEnemy 的兜底分支

#include "AI/BTTaskNode_Patrol.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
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

	// 模式 -1：有编队领队 → 跟随（实际推进在 TickTask）
	// 2026-12-02 加：队伍由队头侦察型当领队，其余队员跟着它走；这条必须排在"沿路点巡逻"之前，
	// 因为跟随者同样被指派了路点（领队死了才退回用）。
	if (Character && Character->HasSquadLeader())
	{
		if (FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory))
		{
			Memory->bHasTarget = false;
		}
		return EBTNodeResult::InProgress;
	}

	// 模式 0：被编队刷怪器指派了**巡逻点路线** → 复用守卫那套寻路（实际推进在 TickTask）
	// 2026-12-02 加：把"巡逻点"寻路上提到 AEnemyCharacter 之后，5 种怪不用另起一套 AI，
	// 直接在 BT_MJEnemy 的巡逻分支里复用同一条路线逻辑（原来只有 ARuinsPatrolGuard 能走）。
	if (Character && Character->HasPatrolPoints())
	{
		if (FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory))
		{
			Memory->bHasTarget = false;
		}
		return EBTNodeResult::InProgress;
	}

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

	// ---- 模式 -1：跟随编队领队（2026-12-02）----
	if (Character && Character->HasSquadLeader())
	{
		AEnemyCharacter* Leader = Character->GetSquadLeader();
		// 目标点 = 领队位置往它身后退「排位 × 间距」：排位 1 紧跟，2/3… 依次往后成一条纵队
		constexpr float FollowSpacing = 180.f;
		const FVector TargetLocation = Leader->GetActorLocation()
			- Leader->GetActorForwardVector() * (FollowSpacing * Character->SquadSlot);

		FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory);
		// 只有"没下发过"或"领队已经漂出半个间距"才重新下指令——
		// 否则每帧重下 MoveTo 会把寻路一直打回起点（这是模式 1 里踩过的同一个坑）。
		const bool bNeedNewTarget = !Memory || !Memory->bHasTarget ||
			FVector::DistSquared(TargetLocation, Memory->CurrentTarget) > FMath::Square(FollowSpacing * 0.5f);
		if (bNeedNewTarget)
		{
			if (Memory)
			{
				Memory->CurrentTarget = TargetLocation;
				Memory->bHasTarget = true;
			}
			AIController->MoveToLocation(TargetLocation, AcceptanceRadius);
		}
		return;
	}

	// ---- 模式 0：沿巡逻点推进（与巡逻守卫同一套寻路）----
	if (Character && Character->HasPatrolPoints())
	{
		ARuinsPatrolPoint* Target = Character->GetPatrolTarget();
		if (!Target)
		{
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
			return;
		}

		const FVector Location = AIPawn->GetActorLocation();
		const FVector TargetLocation = Target->GetActorLocation();
		FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory);

		// 到点就推进（闭环/折返由 AdvancePatrolTarget 处理），并清掉"已下发目标"标记，
		// 这样下一帧会给新目标重新下移动指令
		if (FVector::DistSquared2D(Location, TargetLocation) <= FMath::Square(AcceptanceRadius * 1.5f))
		{
			Character->AdvancePatrolTarget();
			if (Memory) { Memory->bHasTarget = false; }
		}

		const bool bNeedNewTarget = !Memory || !Memory->bHasTarget ||
			FVector::DistSquared(Location, Memory->CurrentTarget) <= FMath::Square(AcceptanceRadius * 2.f);

		if (bNeedNewTarget)
		{
			if (Memory)
			{
				Memory->CurrentTarget = TargetLocation;
				Memory->bHasTarget = true;
			}
			AIController->MoveToLocation(TargetLocation, AcceptanceRadius);
		}
		return;
	}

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
