// 系统：AI / 职责：行为树装饰器，判断AI是否有当前敌人目标（优先读黑板 HasTarget，黑板没配就退回角色自身状态）；继承 BlackboardBase 以观察 HasTarget 变化并触发重新评估 / 信号：无 / 方法：InitializeFromAsset, CalculateRawConditionValue / 依赖：UBTDecorator_BlackboardBase, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 战斗分支（根 Selector 的第一个 Sequence 子节点）
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/Decorators/BTDecorator_BlackboardBase.h"

#include "BTDecorator_HasEnemy.generated.h"

class UBehaviorTree;

UCLASS(meta=(DisplayName="已发现敌人"))
class WANGYI_API UBTDecorator_HasEnemy : public UBTDecorator_BlackboardBase
{
	GENERATED_BODY()

public:
	UBTDecorator_HasEnemy();

	// 黑板键名，必须与 BB_MJEnemy 里的键一致
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasTargetKey = TEXT("HasTarget");

	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
