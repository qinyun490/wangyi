// 系统：AI / 职责：敌人AI控制器，驱动行为树，持有BehaviorTree资产 / 信号：无 / 方法：OnPossess / 依赖：AAIController, UBehaviorTree
// 挂载场景：敌人角色蓝图中作为AIControllerClass
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "EnemyAIController.generated.h"

UCLASS()
class WANGYI_API AEnemyAIController : public AAIController
{
	GENERATED_BODY()
	
public:
	UPROPERTY(EditAnywhere, Category = "BehaviorTree")
	UBehaviorTree* BehaviorTree;
	
	virtual void OnPossess(APawn* InPawn) override;
	
};
