// 系统：AI / 职责：行为树装饰器，判断AI是否有已知的最后敌人位置（优先读黑板 HasLastKnownLocation，黑板没配就退回角色自身状态）；继承 BlackboardBase 以观察该键变化并触发重新评估 / 信号：无 / 方法：InitializeFromAsset, CalculateRawConditionValue / 依赖：UBTDecorator_BlackboardBase, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 警戒分支（根 Selector 的第二个 Sequence 子节点）
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/Decorators/BTDecorator_BlackboardBase.h"

#include "BTDecorator_HasLastLocation.generated.h"

class UBehaviorTree;

UCLASS(meta=(DisplayName="有最后目击位置"))
class WANGYI_API UBTDecorator_HasLastLocation : public UBTDecorator_BlackboardBase
{
	GENERATED_BODY()

public:
	UBTDecorator_HasLastLocation();

	// 黑板键名，必须与 BB_MJEnemy 里的键一致
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasLastKnownLocationKey = TEXT("HasLastKnownLocation");

	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
