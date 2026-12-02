// 系统：AI / 职责：行为树装饰器，判断AI是否有已知的最后敌人位置（优先读黑板 HasLastKnownLocation，黑板没配就退回角色自身状态）/ 信号：无 / 方法：CalculateRawConditionValue / 依赖：UBTDecorator, AEnemyCharacter
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTDecorator.h"
#include "BTDecorator_HasLastLocation.generated.h"

UCLASS(meta=(DisplayName="有最后目击位置"))
class WANGYI_API UBTDecorator_HasLastLocation : public UBTDecorator
{
	GENERATED_BODY()

public:
	UBTDecorator_HasLastLocation();

	// 黑板键名，必须与 BB_MJEnemy 里的键一致
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasLastKnownLocationKey = TEXT("HasLastKnownLocation");

	virtual bool CalculateRawConditionValue(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override;
};
