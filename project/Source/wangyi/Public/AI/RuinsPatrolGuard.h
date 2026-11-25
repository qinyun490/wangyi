// 系统：AI / 职责：遗迹巡逻守卫——带模型的怪物，沿 ARuinsPatrolPoint 组成的路线巡逻；感知到玩家后从巡逻树切到战斗树主动攻击；静态 Populate() 往子关卡批量刷守卫 / 信号：无 / 方法：Populate, GetPatrolTarget, AdvancePatrolTarget, Tick, BeginPlay, UpdateCombat / 依赖：AEnemyCharacter, ARuinsPatrolPoint, UBehaviorTree, USkeletalMesh, UAnimSequence, UAIDataAsset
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

    // 战斗树：平时跑 PatrolTree（纯巡逻），一旦感知到玩家就切到 CombatTree。
    // 为什么是"切树"而不是给 PatrolTree 加战斗分支：BT_RuinsPatrol 是二进制资产，
    // 里**一个战斗节点都没有**（已核对：无 Fire/Look/HasEnemy/MJTarget），而本工程没有
    // 编辑器侧改资产的通道。切到 develop 已经跑通的 BT_MJEnemy 能直接复用
    // Fire / Look / HasEnemy 装饰器 / MJTarget 服务，行为也和 5 种怪保持一致。
    // 切回来**不会丢巡逻进度**：巡逻点存在本类 C++ 的 Points/NextPoint 里，
    // 由 UBTTask_RuinsPatrolPoint 每次运行时向黑板写入 PatrolTarget，不在黑板里持久保存。
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat") TObjectPtr<UBehaviorTree> CombatTree;

private:
    UPROPERTY() TArray<TObjectPtr<ARuinsPatrolPoint>> Points;
    int32 NextPoint = 0;
    int32 Direction = 1;

    // 当前跑的是不是战斗树
    bool bCombatTreeActive = false;
    // 战斗树缺失只报一次，避免每帧刷屏（缺了它就是"看到玩家没反应"，必须让人看见）
    bool bWarnedNoCombatTree = false;
    // 最后一个目标消失后还保持战斗多久（避免玩家一闪身就立刻回去巡逻、来回切树）。
    // 名字带 Tree 是为了和 ACombatCharacter 的战斗态宽限（同名成员，UHT 不允许遮蔽）区分开：
    // 那个管"HUD 血条什么时候变回绿"，这个管"什么时候切回巡逻树"。
    UPROPERTY(EditAnywhere, Category="Combat", meta = (ClampMin = "0")) float CombatTreeExitGraceSeconds = 4.f;
    float CombatTreeExitCountdown = 0.f;

    // 感知到玩家 → 切战斗树；目标消失满宽限 → 切回巡逻树
    void UpdateCombat(float DeltaSeconds);
};
