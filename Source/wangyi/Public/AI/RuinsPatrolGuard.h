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
