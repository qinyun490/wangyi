// 系统：AI / 职责：行为树装饰器，判断AI是否有当前敌人目标 / 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"

#include "BTDecorator_HasEnemy.generated.h"

UCLASS()
class WANGYI_API UBTDecorator_HasEnemy : public UBTDecorator
{
	GENERATED_BODY()
	
public:
	
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
