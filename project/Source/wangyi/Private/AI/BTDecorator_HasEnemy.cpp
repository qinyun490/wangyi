// 系统：AI / 职责：行为树装饰器，判断AI是否有当前敌人目标（优先读黑板 HasTarget，黑板没配就退回角色自身状态）/ 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator, AEnemyCharacter
// 挂载场景：AI行为树蓝图中

#include "AI/BTDecorator_HasEnemy.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTDecorator_HasEnemy::UBTDecorator_HasEnemy()
{
	NodeName = TEXT("MJ Has Enemy");

	// 目标一出现/一丢失就中断当前分支重新评估，否则会对着已经跑掉的目标继续打
	FlowAbortMode = EBTFlowAbortMode::Both;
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
