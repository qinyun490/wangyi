// 系统：AI / 职责：敌人AI控制器，驱动行为树，默认使用 /Game/AI/BT_MJEnemy / 信号：无 / 方法：AEnemyAIController, OnPossess / 依赖：AAIController, UBehaviorTree
// 挂载场景：敌人角色蓝图中作为AIControllerClass

#include "AI/EnemyAIController.h"

#include "BehaviorTree/BehaviorTree.h"
#include "UObject/ConstructorHelpers.h"

AEnemyAIController::AEnemyAIController()
{
	// 路径写死、一定会用到 → 用引用期加载（见通用技术规范 §6.4），
	// 资产不在时只会打一条警告并留空，不会崩。
	static ConstructorHelpers::FObjectFinder<UBehaviorTree> DefaultBehaviorTree(TEXT("/Game/AI/BT_MJEnemy.BT_MJEnemy"));
	if (DefaultBehaviorTree.Succeeded())
	{
		BehaviorTree = DefaultBehaviorTree.Object;
	}
}

void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 没配行为树就安静地什么都不做，避免每只怪都刷一条警告
	if (!BehaviorTree)
	{
		return;
	}

	RunBehaviorTree(BehaviorTree);
}
