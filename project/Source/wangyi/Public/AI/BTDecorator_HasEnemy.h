// 系统：AI / 职责：行为树装饰器，判断AI是否有当前敌人目标（优先读黑板 HasTarget，黑板没配就退回角色自身状态）/ 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator, AEnemyCharacter
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"

#include "BTDecorator_HasEnemy.generated.h"

UCLASS(meta=(DisplayName="已发现敌人"))
class WANGYI_API UBTDecorator_HasEnemy : public UBTDecorator
{
	GENERATED_BODY()

public:
	UBTDecorator_HasEnemy();

	// 黑板键名，必须与 BB_MJEnemy 里的键一致
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasTargetKey = TEXT("HasTarget");

	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
