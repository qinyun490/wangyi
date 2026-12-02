// 系统：AI / 职责：行为树任务节点，把角色转向当前目标（瞄准），对准后返回成功 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AAIController
// 挂载场景：AI行为树蓝图中
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTaskNode_Look.generated.h"

/**
 * 转向任务。用 AIController 的 Focus 让角色持续朝目标转，
 * 对准（偏航误差小于阈值）后返回成功，把执行权交给后续的移动/开火任务。
 *
 * 注意：BT 节点是同一棵树的多个敌人共享的，"已经朝了多久"必须放在每实例内存里，
 * 不能写成节点的成员变量，否则多个怪会互相串。
 */
UCLASS(meta=(DisplayName="看向目标"))
class WANGYI_API UBTTaskNode_Look : public UBTTaskNode
{
	GENERATED_BODY()

public:
	UBTTaskNode_Look();

	// 偏航误差小于这个角度就算对准（度）
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "1", ClampMax = "90"))
	float AcceptanceYawDegrees = 12.f;

	// 超过这个时间还没对准就放弃，避免原地打转卡住行为树（秒）
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0.1"))
	float MaxLookSeconds = 3.f;

	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult) override;
	virtual uint16 GetInstanceMemorySize() const override;
	virtual void InitializeMemory(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTMemoryInit::Type InitType) const override;
};