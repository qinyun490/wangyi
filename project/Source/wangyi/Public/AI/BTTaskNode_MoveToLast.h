// 系统：AI / 职责：行为树任务节点，执行AI移动到最后已知敌人位置 / 信号：无 / 方法：ExecuteTask, TickTask / 依赖：UBTTaskNode
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_MoveToLast.generated.h"

UCLASS(meta=(DisplayName="前往最后目击位置"))
class WANGYI_API UBTTaskNode_MoveToLast : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	UBTTaskNode_MoveToLast();
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;	
};
