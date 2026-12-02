// 系统：AI / 职责：行为树任务节点，执行AI移动到目标位置 / 信号：无 / 方法：ExecuteTask / 依赖：UBTTaskNode
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_Move.generated.h"

UCLASS(meta=(DisplayName="移向目标"))
class WANGYI_API UBTTaskNode_Move : public UBTTaskNode
{
	GENERATED_BODY()
	
public:
	
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;	
	
	
};
