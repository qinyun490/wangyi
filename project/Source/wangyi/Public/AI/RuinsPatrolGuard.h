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
    // 注意：GetPatrolTarget / AdvancePatrolTarget 已上提到 AEnemyCharacter（2026-12-02），
    // 本类不再自己声明，直接用基类那份——这样 5 种怪和守卫走的是同一套寻路。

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

    // ==== 卡死绕行（2026-11-25）====
    // 两只守卫迎头相遇时会互相顶住、谁都走不动（双方都在"挤"，谁也不让）。
    // 三层处理：
    //   ① 构造函数开 RVO 避让（bUseRVOAvoidance）——引擎给"两个 mover 迎头相遇"的标准解法，
    //      本工程此前从没开过，所以两边只会硬挤；
    //   ② 本类在 Tick 里检测"想走但速度≈0"，超时就找一条最近的横向可通行点绕过去；
    //   ③ 横向量按 UniqueID 取左/右——相遇的两只 ID 不同，会各自往相反方向让，打破对称，不会继续顶死。
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float StuckSpeedThreshold = 12.f;
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float StuckSeconds = 0.7f;
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float DetourLateralDistance = 160.f;
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float DetourCooldownSeconds = 1.5f;

    // 算一个"绕开挡路者"的落脚点：从当前位置朝目标方向横向偏移，再投影到导航网格上。
    // 投影失败（该点不在导航网格上 / 没有导航数据）返回 false，调用方这次就放弃绕行，不要乱走。
    bool ComputeDetourPoint(const FVector& Target, FVector& OutPoint) const;

private:
    // 巡逻点与进度（Points/NextPoint/Direction）已上提到 AEnemyCharacter（2026-12-02），
    // 本类不再自己持有一份：5 种怪与守卫共用同一套路点寻路，避免两套实现漂移。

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

    // 卡死绕行：想走却没动 → 绕一个横向可通行点
    void UpdateStuckDetour(float DeltaSeconds);
    float StuckTimer = 0.f;
    float DetourCooldown = 0.f;
};
