// 系统：AI / 职责：把 AEnemyCharacter 的感知结果同步到黑板（TargetActor / HasTarget / LastKnownLocation / HasLastKnownLocation），供行为树分支与任务读取 / 信号：无 / 方法：TickNode / 依赖：UBTService, AEnemyCharacter, UBlackboardComponent
// 挂载场景：BT_MJEnemy 根节点的 Service
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_MJTarget.generated.h"

/**
 * 感知同步服务。每隔 Interval 秒把敌人当前的感知状态写进黑板。
 * 行为树只读黑板、不直接读角色，这样策划在编辑器里就能看清判定依据，
 * 以后要加"听觉/声音诱饵"也只需要改这个服务，不用动树。
 */
UCLASS()
class WANGYI_API UBTService_MJTarget : public UBTService
{
	GENERATED_BODY()

public:
	UBTService_MJTarget();

	// 以下键名必须与 BB_MJEnemy 里的键一致
	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName TargetActorKey = TEXT("TargetActor");

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasTargetKey = TEXT("HasTarget");

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName LastKnownLocationKey = TEXT("LastKnownLocation");

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FName HasLastKnownLocationKey = TEXT("HasLastKnownLocation");

protected:
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
