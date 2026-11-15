#pragma once
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "RuinsPatrolTasks.generated.h"

UCLASS()
class WANGYI_API UBTTask_RuinsPatrolPoint : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_RuinsPatrolPoint();
    UPROPERTY(EditAnywhere, Category="Patrol") bool bAdvanceAfterArrival = false;
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};

UCLASS()
class WANGYI_API UBTTask_RuinsMoveToPoint : public UBTTask_MoveTo
{
    GENERATED_BODY()
public:
    UBTTask_RuinsMoveToPoint();
};
