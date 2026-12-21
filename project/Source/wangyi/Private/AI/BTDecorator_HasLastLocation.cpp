// 系统：AI / 职责：行为树装饰器，判断AI是否有已知的最后敌人位置（优先读黑板 HasLastKnownLocation，黑板没配就退回角色自身状态）；继承 BlackboardBase 以观察该键变化并触发重新评估 / 信号：无 / 方法：InitializeFromAsset, CalculateRawConditionValue / 依赖：UBTDecorator_BlackboardBase, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 警戒分支（根 Selector 的第二个 Sequence 子节点）

#include "AI/BTDecorator_HasLastLocation.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTDecorator_HasLastLocation::UBTDecorator_HasLastLocation()
{
	NodeName = TEXT("MJ Has Last Known Location");

	// 警戒分支：只要"还有没查过的最后位置"就继续查，查到就自然退出
	FlowAbortMode = EBTFlowAbortMode::Self;
	BlackboardKey.SelectedKeyName = HasLastKnownLocationKey;
}

void UBTDecorator_HasLastLocation::InitializeFromAsset(UBehaviorTree& Asset)
{
	// 同 HasEnemy：把资产里的键名同步给 BlackboardKey，基类据此注册观察者
	BlackboardKey.SelectedKeyName = HasLastKnownLocationKey;
	Super::InitializeFromAsset(Asset);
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
