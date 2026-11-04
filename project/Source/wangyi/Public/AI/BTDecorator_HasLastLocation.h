// 系统：AI / 职责：行为树装饰器，判断AI是否有已知的最后敌人位置 / 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "BTDecorator_HasLastLocation.generated.h"

UCLASS()
class WANGYI_API UBTDecorator_HasLastLocation : public UBTDecorator
{
	GENERATED_BODY()
public:
	
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
