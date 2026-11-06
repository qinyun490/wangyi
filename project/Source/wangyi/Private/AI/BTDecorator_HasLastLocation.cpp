// 系统：AI / 职责：行为树装饰器，判断AI是否有已知的最后敌人位置（优先读黑板 HasLastKnownLocation，黑板没配就退回角色自身状态）/ 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator, AEnemyCharacter
// 挂载场景：AI行为树蓝图中

#include "AI/BTDecorator_HasLastLocation.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTDecorator_HasLastLocation::UBTDecorator_HasLastLocation()
{
	NodeName = TEXT("MJ Has Last Known Location");

	// 警戒分支：只要"还有没查过的最后位置"就继续查，查到就自然退出
	FlowAbortMode = EBTFlowAbortMode::Self;
}

bool UBTDecorator_HasLastLocation::CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const
{
	// 优先读黑板（由 BTService_MJTarget 每 0.1 秒同步一次）
	if (const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent())
	{
		if (!HasLastKnownLocationKey.IsNone() && Blackboard->GetKeyID(HasLastKnownLocationKey) != FBlackboard::InvalidKey)
		{
			return Blackboard->GetValueAsBool(HasLastKnownLocationKey);
		}
	}

	// 黑板没配这个键就退回读角色自身状态
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController) return false;

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character) return false;

	return Character->bHasLastLocation;
}
