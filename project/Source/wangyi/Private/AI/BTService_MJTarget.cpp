// 系统：AI / 职责：把 AEnemyCharacter 的感知结果同步到黑板 / 信号：无 / 方法：TickNode / 依赖：UBTService, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 根节点的 Service

#include "AI/BTService_MJTarget.h"

#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UBTService_MJTarget::UBTService_MJTarget()
{
	NodeName = TEXT("MJ Update Target");

	// 0.1 秒一次足够跟上感知刷新，也不至于每帧写黑板
	Interval = 0.1f;
	RandomDeviation = 0.f;
	bNotifyTick = true;
}

void UBTService_MJTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* AIController = OwnerComp.GetAIOwner();
	if (!AIController)
	{
		return;
	}

	AEnemyCharacter* Character = Cast<AEnemyCharacter>(AIController->GetPawn());
	if (!Character)
	{
		return;
	}

	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (!Blackboard)
	{
		return;
	}

	// 感知结果已经由 AEnemyCharacter 算好（只认玩家控制的 Pawn，避免把别的怪当敌人），
	// 这里只做"角色状态 → 黑板"的搬运。
	AActor* Target = Character->CurrentEnemy.Get();

	Blackboard->SetValueAsObject(TargetActorKey, Target);
	Blackboard->SetValueAsBool(HasTargetKey, Target != nullptr);
	Blackboard->SetValueAsVector(LastKnownLocationKey, Character->LastLocation);
	Blackboard->SetValueAsBool(HasLastKnownLocationKey, Character->bHasLastLocation);
}
