// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/BTTaskNode_Move.h"
#include "AIController.h"
#include "AI/EnemyCharacter.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"   // EPathFollowingRequestResult
#include "Systems/RuinsPerfStats.h"

// 最近一次"寻路追击"失败的世界时间。
// 这张图的导航网格不连通，寻路的成功率是 0；而本节点 ExecuteTask 每次都返回 Succeeded，
// 行为树会立刻重进，等于每帧都给 42 只怪各发一次注定失败的寻路请求。
// 失败后 2 秒内直接走直线，过了再重试一次寻路——导航网格一旦修好会自动切回正常寻路。
static double GLastChasePathfindFailureTime = -1000.0;

EBTNodeResult::Type UBTTaskNode_Move::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return EBTNodeResult::Failed;
	
	APawn* AIPawn = AIController->GetPawn();
	if (!AIPawn) return EBTNodeResult::Failed;
	
	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIPawn);
	if (!Character) return EBTNodeResult::Failed;
	
	AActor* Enemy = Character->CurrentEnemy.Get();
	if (!Enemy) return EBTNodeResult::Failed;
	
	FVector Start = AIPawn->GetActorLocation();
	FVector End = Enemy->GetActorLocation();
	
	// 停在"这一型自己的攻击距离"上：近战贴脸、远程拉开。
	// 原来写死 500，近战怪的剑只有 250 够不着，会走到跟前挥空。
	const float StopDistance = FMath::Max(50.f, Character->GetPreferredAttackRange());

	DrawDebugLine(AIPawn->GetWorld(), Start, End, FColor::Red, false, 1.0f);
	// 2026-12-02：追击也要有"寻路失败就直线过去"的兜底。
	// 真机实测这张图里两点之间找不到连通路径（FindPathToLocationSynchronously 返回 0 个点），
	// MoveToActor 会当场 Failed —— 怪就永远走不到玩家跟前，表现就是"怪物不会攻击"。
	// 先按寻路走（正常情况下更聪明），失败了再退化成直线逼近。
	const double Now = AIPawn->GetWorld()->GetTimeSeconds();
	const double SinceFailure = Now - GLastChasePathfindFailureTime;
	const bool bTryPathfinding = SinceFailure > 2.0 || SinceFailure < 0.0;   // 负值＝计时重置过（重开一局），照常重试
	if (bTryPathfinding)
	{
		++GRuinsPerf.PathRequests;
		const EPathFollowingRequestResult::Type MoveResult = AIController->MoveToActor(Enemy, StopDistance);
		if (MoveResult != EPathFollowingRequestResult::Failed)
		{
			return EBTNodeResult::Succeeded;
		}
		++GRuinsPerf.PathFindFailures;
		GLastChasePathfindFailureTime = Now;
	}

	AIController->MoveToActor(Enemy, StopDistance,
		/*bStopOnOverlap*/ true, /*bUsePathfinding*/ false,
		/*bCanStrafe*/ false, /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
	
	return EBTNodeResult::Succeeded;
}
