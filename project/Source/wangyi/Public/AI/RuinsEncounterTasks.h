// 系统：AI / 职责：守卫遭遇战行为树节点（感知服务、后撤点、面向目标） / 信号：无 / 方法：见 UBTService_RuinsSense、UBTTask_RuinsFindRetreat、UBTTask_RuinsFaceTarget / 依赖：UBTService, UBTTaskNode
#pragma once

#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BTTaskNode.h"
#include "RuinsEncounterTasks.generated.h"

UCLASS(meta=(DisplayName="更新感知与射程"))
class WANGYI_API UBTService_RuinsSense : public UBTService
{
    GENERATED_BODY()
public:
    UBTService_RuinsSense();
    virtual void TickNode(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds) override;
};

UCLASS(meta=(DisplayName="寻找后撤点"))
class WANGYI_API UBTTask_RuinsFindRetreat : public UBTTaskNode
{
    GENERATED_BODY()
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory) override;
};

UCLASS(meta=(DisplayName="面向目标"))
class WANGYI_API UBTTask_RuinsFaceTarget : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_RuinsFaceTarget();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory) override;
    virtual void TickTask(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds) override;
};

UCLASS(meta=(DisplayName="执行本次攻击"))
class WANGYI_API UBTTask_RuinsStrike : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UBTTask_RuinsStrike();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory) override;
    virtual void TickTask(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& Owner, uint8* Memory) override;
};

UCLASS(meta=(DisplayName="结束归位"))
class WANGYI_API UBTTask_RuinsFinishReturn : public UBTTaskNode
{
    GENERATED_BODY()
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Owner, uint8* Memory) override;
};