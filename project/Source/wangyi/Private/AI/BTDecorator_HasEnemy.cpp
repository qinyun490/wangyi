// 系统：AI / 职责：行为树装饰器，判断AI是否有当前敌人目标（优先读黑板 HasTarget，黑板没配就退回角色自身状态）；继承 BlackboardBase 以观察 HasTarget 变化并触发重新评估 / 信号：无 / 方法：InitializeFromAsset, CalculateRawConditionValue / 依赖：UBTDecorator_BlackboardBase, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 战斗分支（根 Selector 的第一个 Sequence 子节点）

#include "AI/BTDecorator_HasEnemy.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTDecorator_HasEnemy::UBTDecorator_HasEnemy()
{
	NodeName = TEXT("MJ Has Enemy");

	// 目标一出现/一丢失就中断当前分支重新评估，否则会对着已经跑掉的目标继续打
	FlowAbortMode = EBTFlowAbortMode::Both;
	BlackboardKey.SelectedKeyName = HasTargetKey;
}

void UBTDecorator_HasEnemy::InitializeFromAsset(UBehaviorTree& Asset)
{
	// 资产里的键名是 HasTargetKey（旧资产保存的也是这个字段）；把它同步给
	// BlackboardBase 的 BlackboardKey，基类才会在 OnBecomeRelevant 注册观察者、
	// 在 HasTarget 变化时 RequestExecution —— 否则 Patrol 任务永远占着树，战斗分支进不去。
	BlackboardKey.SelectedKeyName = HasTargetKey;
	Super::InitializeFromAsset(Asset);
}

bool UBTDecorator_HasEnemy::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const
{
	// 优先读黑板（由 BTService_MJTarget 每 0.1 秒同步一次）
	if (const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent())
	{
		if (!HasTargetKey.IsNone() && Blackboard->GetKeyID(HasTargetKey) != FBlackboard::InvalidKey)
		{
			return Blackboard->GetValueAsBool(HasTargetKey);
		}
	}

	// 黑板没配这个键（例如临时测试用的树）就退回读角色自身状态
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return false;

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character) return false;

	return Character->CurrentEnemy.IsValid();
}
