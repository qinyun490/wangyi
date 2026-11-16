// 系统：AI / 职责：遗迹巡逻守卫——带模型的怪物，沿 ARuinsPatrolPoint 组成的路线巡逻；静态 Populate() 往子关卡批量刷守卫 / 信号：无 / 方法：Populate, GetPatrolTarget, AdvancePatrolTarget, Tick, BeginPlay / 依赖：AEnemyCharacter, ARuinsPatrolPoint, UBehaviorTree, USkeletalMesh, UAnimSequence
// 挂载场景：由 ARuinsMapGameMode 在子关卡加载后 Populate 出来；也可在关卡里直接摆
#pragma once

#include "AI/EnemyCharacter.h"
#include "RuinsPatrolGuard.generated.h"

class ARuinsPatrolPoint;
class UAnimSequence;
class UBehaviorTree;

UCLASS(Blueprintable)
class WANGYI_API ARuinsPatrolGuard : public AEnemyCharacter
{
    GENERATED_BODY()
public:
    ARuinsPatrolGuard();
    static void Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass);
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    ARuinsPatrolPoint* GetPatrolTarget() const;
    void AdvancePatrolTarget();

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<UBehaviorTree> PatrolTree;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<USkeletalMesh> MonsterMesh;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Patrol") TObjectPtr<UAnimSequence> WalkAnimation;
private:
    UPROPERTY() TArray<TObjectPtr<ARuinsPatrolPoint>> Points;
    int32 NextPoint = 0;
    int32 Direction = 1;
};
