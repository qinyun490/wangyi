// 系统：AI / 职责：敌人AI控制器，驱动行为树，默认使用 /Game/怪物/行为/BT_通用敌人 / 信号：无 / 方法：AEnemyAIController, OnPossess / 依赖：AAIController, UBehaviorTree
// 挂载场景：敌人角色蓝图中作为AIControllerClass
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "EnemyAIController.generated.h"

UCLASS(meta=(DisplayName="敌人控制器"))
class WANGYI_API AEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AEnemyAIController();

	// 默认指向 BT_通用敌人（构造函数里用引用期加载填好），编辑器里可在蓝图子类上覆盖
	UPROPERTY(EditAnywhere, Category="行为树", meta=(DisplayName="行为树"))
	UBehaviorTree* BehaviorTree;

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaSeconds) override;
};