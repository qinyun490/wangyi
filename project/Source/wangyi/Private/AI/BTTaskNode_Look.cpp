// 系统：AI / 职责：行为树任务节点，把角色转向当前目标（瞄准），对准后返回成功 / 信号：无 / 方法：ExecuteTask, TickTask, OnTaskFinished / 依赖：UBTTaskNode, AEnemyCharacter, AAIController
// 挂载场景：AI行为树蓝图中

#include "AI/BTTaskNode_Look.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"

namespace
{
	/** 每实例内存：记录已经朝了多久，用于超时退出 */
	struct FBTLookTaskMemory
	{
		float ElapsedSeconds = 0.f;
	};
}

UBTTaskNode_Look::UBTTaskNode_Look()
{
	NodeName = TEXT("MJ Look At Target");
	bNotifyTick = true;
}

uint16 UBTTaskNode_Look::GetInstanceMemorySize() const
{
	return sizeof(FBTLookTaskMemory);
}

void UBTTaskNode_Look::InitializeMemory(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTMemoryInit::Type InitType) const
{
	Super::InitializeMemory(OwnerComp, NodeMemory, InitType);

	if (FBTLookTaskMemory* Memory = CastInstanceNodeMemory<FBTLookTaskMemory>(NodeMemory))
	{
		Memory->ElapsedSeconds = 0.f;
	}
}

EBTNodeResult::Type UBTTaskNode_Look::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		return EBTNodeResult::Failed;
	}

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character)
	{
		return EBTNodeResult::Failed;
	}

	AActor* Target = Character->CurrentEnemy.Get();
	if (!Target)
	{
		// 没目标就不该进这个分支（装饰器会拦住），返回失败让树重新评估
		return EBTNodeResult::Failed;
	}

	if (FBTLookTaskMemory* Memory = CastInstanceNodeMemory<FBTLookTaskMemory>(NodeMemory))
	{
		Memory->ElapsedSeconds = 0.f;
	}

	// 交给控制器持续注视目标，角色会跟着转
	AIController->SetFocus(Target, EAIFocusPriority::Gameplay);

	return EBTNodeResult::InProgress;
}

void UBTTaskNode_Look::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}

	AActor* Target = Character->CurrentEnemy.Get();
	if (!Target)
	{
		// 目标没了：继续朝也没意义，算成功让上层重新选分支
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
		return;
	}

	if (FBTLookTaskMemory* Memory = CastInstanceNodeMemory<FBTLookTaskMemory>(NodeMemory))
	{
		Memory->ElapsedSeconds += DeltaSeconds;
		if (Memory->ElapsedSeconds >= MaxLookSeconds)
		{
			// 一直对不准（例如玩家绕着跑），放弃瞄准，交给移动任务去追
			FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
			return;
		}
	}

	const FRotator Desired = (Target->GetActorLocation() - Character->GetActorLocation()).Rotation();
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, Desired.Yaw));
	if (YawError <= AcceptanceYawDegrees)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
	}
}

void UBTTaskNode_Look::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type TaskResult)
{
	// 任务结束就松开注视，避免角色一直盯着已经失效的目标
	if (AAIController* AIController = OwnerComp.GetAIOwner())
	{
		AIController->ClearFocus(EAIFocusPriority::Gameplay);
	}

	Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}
