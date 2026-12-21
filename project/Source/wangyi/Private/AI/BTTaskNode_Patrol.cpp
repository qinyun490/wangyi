// 系统：AI / 职责：行为树任务节点，巡逻——有巡逻路线就沿路线行进（巡逻队），没有就随机找可达点游荡 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AMJPatrolRoute
// 挂载场景：BT_MJEnemy 的兜底分支

#include "AI/BTTaskNode_Patrol.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadDiag.h"
#include "AIController.h"
#include "Gameplay/MJPatrolRoute.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Pawn.h"
#include "Systems/RuinsPerfStats.h"

namespace
{
	/** 每实例内存：沿路线行进时的当前目标点 */
	struct FBTPatrolTaskMemory
	{
		FVector CurrentTarget = FVector::ZeroVector;
		bool bHasTarget = false;
		// 上一次下发的目标是不是"跟队"目标（模式 -1）。
		// 领队一死，跟随者必须先把这个记忆丢掉：否则它会拿"领队的最后位置"当参照，
		// 判断"我已经在目标附近了"，于是永远不往自己的路点下指令 —— 表现就是站在原地不动。
		bool bFollowingLeader = false;
		// 上一次重下移动指令的时间（2026-12-08 治"掉帧"）：跟随者原来只要领队漂出半个间距就重下，
		// 领队以 2m/s 走时约 **0.45 秒一次**，42 只跟随者 → 每秒几十次 MoveTo（每次都打回路径跟随）。
		double LastIssueTime = 0.0;
	};

	/**
	 * 统一的"去某个路点"调用（2026-12-02 修"原地不动"的真因）。
	 *
	 * 必须显式打开 bProjectDestinationToNavigation：
	 * AAIController::MoveToLocation 的这个参数**默认是 false**，而巡逻路点是手摆在关卡里的，
	 * 常常比地面高/低一点、或者压在台阶边沿——不投影就当场 Failed，行为树那边看起来什么都正常，
	 * 实际上一帧都没走。真机日志实测：MoveStatus=Idle、速度 0、离目标 22m、MoveTo 返回 0(Failed)，
	 * 而导航系统和"人是否在导航网格上"都是好的。
	 *
	 * bAllowPartialPath 保持 true：目标仍不可达时也走到能走的最远处，总比原地站着强。
	 */
	EPathFollowingRequestResult::Type MoveToNavPoint(AAIController* Controller, const FVector& Location, float AcceptanceRadius,
		bool bAllowPathfinding = true)
	{
		if (!Controller)
		{
			return EPathFollowingRequestResult::Failed;
		}

		// 寻路失败缓存（2026-12-08 修"掉帧 3 FPS"）：
		// 这张图的导航是用 25~31 万三角面的碰撞体烤出来的，而且网格不连通 —— 绝大多数寻路都会**白做一次昂贵的同步查询**。
		// 真机基线：43 只怪 + 跟随者每 0.45 秒重下一次指令 → 路径请求 31~111 次/秒 → **均值 300~450 ms/帧**。
		// 这里记住"这个 AI 刚失败过"，在 RetrySeconds 内直接走直线，不再白花那次寻路。
		static TMap<TWeakObjectPtr<AAIController>, double> GPatrolPathfindFailedAt;
		constexpr double RetrySeconds = 10.0;
		UWorld* World = Controller->GetWorld();
		const double Now = World ? World->GetTimeSeconds() : 0.0;

		bool bTryPathfinding = bAllowPathfinding;
		if (bTryPathfinding)
		{
			if (const double* FailedAt = GPatrolPathfindFailedAt.Find(Controller))
			{
				if (Now - *FailedAt < RetrySeconds)
				{
					bTryPathfinding = false;   // 刚失败过，别再问一次
				}
			}
		}

		if (bTryPathfinding)
		{
			// 路径请求计数（仪表）：只有**真的去问导航**才计一次，直线兜底不查导航、不算路径请求。
			++GRuinsPerf.PathRequests;
			const EPathFollowingRequestResult::Type Result = Controller->MoveToLocation(Location, AcceptanceRadius,
				/*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
				/*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false,
				/*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
			if (Result != EPathFollowingRequestResult::Failed)
			{
				GPatrolPathfindFailedAt.Remove(Controller);   // 成功过就清掉失败记忆
				return Result;
			}
			++GRuinsPerf.PathFindFailures;
			GPatrolPathfindFailedAt.Add(Controller, Now);
			// 失败记忆表兜底：掉线/重开会让旧条目越积越多，超过 256 条时清掉已失效的
			if (GPatrolPathfindFailedAt.Num() > 256)
			{
				for (auto It = GPatrolPathfindFailedAt.CreateIterator(); It; ++It)
				{
					if (!It.Key().IsValid())
					{
						It.RemoveCurrent();
					}
				}
			}
			static bool bWarnedOnce = false;
			if (!bWarnedOnce)
			{
				bWarnedOnce = true;
				UE_LOG(LogTemp, Warning, TEXT("[AI] 巡逻寻路失败（这张图的导航网格多半不连通），已退化为直线移动；只提示一次"));
			}
		}

		// 直线兜底（bUsePathfinding=false）：**不查导航**，代价几乎为零。
		// 2026-12-02 真机实测：导航数据是好的（RecastNavMesh-Default，本 Pawn 也拿得到），
		// 但两点之间找不到连通路径（FindPathToLocationSynchronously 返回 0 个点），
		// 于是所有巡逻 MoveTo 全部 Failed —— 表现就是整队站着不动。
		// 能走多远走多远，撞墙有碰撞挡着，总比原地发呆强。
		return Controller->MoveToLocation(Location, AcceptanceRadius,
			/*bStopOnOverlap*/ true, /*bUsePathfinding*/ false,
			/*bProjectDestinationToNavigation*/ false, /*bCanStrafe*/ false,
			/*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
	}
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
		Memory->bFollowingLeader = false;
	}
}

EBTNodeResult::Type UBTTaskNode_Patrol::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;

	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);

	// 调度器直驱行进（2026-12-21）：由 ARuinsSquadDirector 沿路径直接摆位，行为树不发 MoveTo/不寻路
	if (Character && Character->IsSchedulerDriven()) { FBTPatrolTaskMemory* M = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory); if (M) { M->bHasTarget = false; M->bFollowingLeader = false; } return EBTNodeResult::InProgress; }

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
		MoveToNavPoint(AIController, RandomPoint, AcceptanceRadius);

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

	// 调度器直驱行进（2026-12-21）：不发 MoveTo，清掉"已下发目标"记忆，等战斗恢复后再下发
	if (Character && Character->IsSchedulerDriven()) { FBTPatrolTaskMemory* M = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory); if (M) { M->bHasTarget = false; M->bFollowingLeader = false; } return; }

	// ---- 模式 -1：跟随编队领队（2026-12-02）----
	AEnemyCharacter* Leader = (Character && Character->HasSquadLeader()) ? Character->GetSquadLeader() : nullptr;
	if (!IsValid(Leader))
	{
		// 领队没了（可能就在这一帧被销毁）：当作"没有领队"，直接落到下面的模式 0。
		// HasSquadLeader() 已经排除了 PendingKill，这里只是双保险，避免解引用已销毁对象。
		Leader = nullptr;
	}
	if (Character && Leader)
	{
		FBTPatrolTaskMemory* Memory = CastInstanceNodeMemory<FBTPatrolTaskMemory>(NodeMemory);

		// 方向取"稳定方向"（① 领队速度方向 ② 路线方向），**不再**用领队的前向向量：
		// 领队原地转身会让前向向量画圆，跟随者就跟着绕圈（2026-12-07 治"原地转圈"）。
		const ARuinsPatrolPoint* LeaderNext = Leader->GetPatrolTarget();
		FVector Direction = FVector::ZeroVector;
		const bool bHasDirection = ComputeFollowDirection(Leader->GetVelocity(), Leader->GetActorLocation(),
			LeaderNext ? LeaderNext->GetActorLocation() : FVector::ZeroVector, LeaderNext != nullptr, Direction);
		if (!bHasDirection)
		{
			// 领队站着不动、又拿不到路线方向 → **不下发移动指令**，原地待命（别绕着它画圈）。
			// "已下发目标"的记忆一并作废：等领队真的动起来（或有了下一路点）再重新下发。
			if (Memory)
			{
				Memory->bHasTarget = false;
				Memory->bFollowingLeader = false;
			}
			return;
		}

		// 目标点 = 领队位置往"稳定方向"的身后退「排位 × 间距」：排位 1 紧跟，2/3… 依次往后成一条纵队
		const FVector TargetLocation = ComputeFollowTarget(Leader->GetActorLocation(), Direction, Character->SquadSlot);
		const FVector OwnLocation = AIPawn->GetActorLocation();

		// 已经在位就别再发：离目标点 ≤ 到达半径 × 1.5 时重下只会在原地反复打回寻路，把自己绕在原地
		const bool bAlreadyInPlace = Memory && Memory->bHasTarget && Memory->bFollowingLeader
			&& FVector::DistSquared2D(OwnLocation, TargetLocation) <= FMath::Square(AcceptanceRadius * 1.5f);

		// 只有"没下发过"、或（离位够远/目标漂移够多 **且** 距上一次下发超过最小间隔）才重下指令：
		// 否则每帧重下 MoveTo 会把寻路一直打回起点（模式 1 踩过的坑）。
		// 2026-12-08 加的"最小间隔 1 秒"很关键：领队以 2m/s 前进时，按漂移判据约 0.45 秒就会重下一次，
		// 42 只跟随者叠起来就是每秒几十次 MoveTo —— 这是 3 FPS 的直接来源之一。
		UWorld* World = AIPawn->GetWorld();
		const double NowSeconds = World ? World->GetTimeSeconds() : 0.0;
		constexpr double MinIssueInterval = 1.0;
		constexpr float RepathDistance = 300.f;   // 离自己的队位超过 3 米才值得重下
		const float DistanceToSlot = FVector::Dist2D(OwnLocation, TargetLocation);
		const bool bTooFarFromSlot = DistanceToSlot > RepathDistance;
		const bool bDrifted = Memory && Memory->bHasTarget
			&& FVector::DistSquared(TargetLocation, Memory->CurrentTarget) > FMath::Square(FollowSpacing * 0.5f);
		const bool bIntervalOk = !Memory || (NowSeconds - Memory->LastIssueTime) >= MinIssueInterval;
		const bool bNeedNewTarget = !bAlreadyInPlace && (!Memory || !Memory->bHasTarget || !Memory->bFollowingLeader ||
			((bTooFarFromSlot || bDrifted) && bIntervalOk));
		if (bNeedNewTarget)
		{
			if (Memory)
			{
				Memory->CurrentTarget = TargetLocation;
				Memory->bHasTarget = true;
				Memory->bFollowingLeader = true;
				Memory->LastIssueTime = NowSeconds;
			}
			// **跟随者不查导航**：它跟的是已经在地面路径上的领队，直线过去就够；
			// 在这张"导航不连通 + 高面数"的图上，每查一次都是几十毫秒起步。
			MoveToNavPoint(AIController, TargetLocation, AcceptanceRadius, /*bAllowPathfinding*/ false);
		}

		// 跟随诊断（只在 Ruins.SquadDiag 打开时打）：自己 / 目标 / 方向来源，用来确认"不再绕圈"
		if (GRuinsSquadDiag > 0)
		{
			const TCHAR* SourceLabel = (Leader->GetVelocity().Size2D() >= FollowMinLeaderSpeed)
				? TEXT("领队速度方向") : TEXT("路线方向");
			UE_LOG(LogTemp, Display, TEXT("[Squad] 跟随诊断 %s：自己 (%.0f, %.0f) → 目标 (%.0f, %.0f)（方向来源=%s、排位 %d、间距 %.0f、已在位=%d）"),
				*Character->GetName(), OwnLocation.X, OwnLocation.Y, TargetLocation.X, TargetLocation.Y,
				SourceLabel, Character->SquadSlot, FollowSpacing * Character->SquadSlot, bAlreadyInPlace ? 1 : 0);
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

		// 从"跟队"切回"沿路点"的第一帧：把跟队目标作废，强制下面给新路点下一次移动指令。
		if (Memory && Memory->bFollowingLeader)
		{
			Memory->bHasTarget = false;
			Memory->bFollowingLeader = false;
		}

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
			MoveToNavPoint(AIController, TargetLocation, AcceptanceRadius);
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
			MoveToNavPoint(AIController, NewTarget, AcceptanceRadius);
		}
		return;
	}

	// ---- 模式 2：随机游荡，走完就结束 ----
	if (AIController->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}
