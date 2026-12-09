// 系统：AI / 职责：敌人AI控制器，驱动行为树——默认用本项目的 /Game/AI/BT_MJEnemy（含巡逻/开火/目标服务），缺失时回退到 /Game/怪物/行为/BT_通用敌人 / 信号：无 / 方法：AEnemyAIController, OnPossess / 依赖：AAIController, UBehaviorTree
// 挂载场景：敌人角色蓝图中作为AIControllerClass

#include "AI/EnemyAIController.h"

#include "BehaviorTree/BehaviorTree.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsSquadDiag.h"
#include "Systems/RuinsPerfStats.h"
#include "Navigation/PathFollowingComponent.h"

AEnemyAIController::AEnemyAIController()
{
	// 路径写死、一定会用到 → 用引用期加载（见通用技术规范 §6.4），
	// 资产不在时只会打一条警告并留空，不会崩。
	//
	// 2026-12-02 合并 main 时的重要决定：main 的版本把这里改成了它的中文树
	// /Game/怪物/行为/BT_通用敌人，但**那棵树里没有我们的 AI 节点**
	// （已核对二进制：不含 BTTaskNode_Patrol / BTTaskNode_Fire / BTService_MJTarget），
	// 一旦加载它，五种怪就不会巡逻、不会开火——等于把我们的战斗与编队全废掉。
	// 所以这里**优先用我们这棵 BT_MJEnemy**，main 的中文树只作为兜底（两套资产并存）。
	static ConstructorHelpers::FObjectFinder<UBehaviorTree> DefaultBehaviorTree(TEXT("/Game/AI/BT_MJEnemy.BT_MJEnemy"));
	static ConstructorHelpers::FObjectFinder<UBehaviorTree> FallbackBehaviorTree(TEXT("/Game/怪物/行为/BT_通用敌人.BT_通用敌人"));
	if (DefaultBehaviorTree.Succeeded())
	{
		BehaviorTree = DefaultBehaviorTree.Object;
	}
	else if (FallbackBehaviorTree.Succeeded())
	{
		BehaviorTree = FallbackBehaviorTree.Object;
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

		if (GRuinsNoPathFollow > 0)
	{
		if (UPathFollowingComponent* PF = GetPathFollowingComponent())
		{
			PF->Deactivate();   // 分诊：停掉路径跟随（BT 照跑、移动组件照 tick）
		}
	}
if (GRuinsNoBT > 0)
	{
		return;   // 卡顿分诊：不跑行为树
	}
	RunBehaviorTree(BehaviorTree);
}
void AEnemyAIController::Tick(float DeltaSeconds)
{
	// 控制器 tick 计时（2026-12-08 诊断）：行为树 + 路径跟随都在这里，用来和"世界 tick"对账。
	const double Start = FPlatformTime::Seconds();
	Super::Tick(DeltaSeconds);
	GRuinsPerf.ControllerTickSeconds += FPlatformTime::Seconds() - Start;
}