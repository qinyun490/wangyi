// 系统：AI / 职责：行为树任务节点，执行AI开火动作（巡逻队五型怪走守卫同款攻击流程） / 信号：无 / 方法：ExecuteTask, TickTask, AbortTask / 依赖：UBTTaskNode, AMJEnemyBase
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_Fire.generated.h"

UCLASS(meta=(DisplayName="向目标开火"))
class WANGYI_API UBTTaskNode_Fire : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	UBTTaskNode_Fire();
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;	
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;

	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};
