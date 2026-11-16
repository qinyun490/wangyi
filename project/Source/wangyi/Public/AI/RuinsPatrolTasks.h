// 系统：AI / 职责：巡逻行为树任务——选点任务（把当前巡逻点写进黑板的 PatrolTarget，可顺带推进到下一点）与移动到该点的移动任务 / 信号：无 / 方法：UBTTask_RuinsPatrolPoint::ExecuteTask / 依赖：UBTTaskNode, UBTTask_MoveTo, ARuinsPatrolGuard
// 挂载场景：BT_RuinsPatrol 里的节点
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
