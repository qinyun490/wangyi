// 系统：AI / 职责：遗迹巡逻守卫——带模型的怪物，沿 ARuinsPatrolPoint 组成的路线巡逻；感知到玩家后从巡逻树切到战斗树主动攻击；同时承载 main 并入的「遭遇状态机」（伏击/精英/追击/攻击/归位）与 Boss 激光 / 信号：无 / 方法：Populate, SpawnOnRoute, Tick, BeginPlay, UpdateCombat, SenseEncounter, TryBeginStrike, TickStrike / 依赖：AEnemyCharacter, ARuinsPatrolPoint, UBehaviorTree, USkeletalMesh, UAnimSequence, UAIDataAsset, ARuinsBossBeam
// 挂载场景：由 ARuinsMapGameMode 在子关卡加载后 Populate 出来；也可在关卡里直接摆
#pragma once

#include "AI/EnemyCharacter.h"
#include "Subsystems/WorldSubsystem.h"
#include "RuinsPatrolGuard.generated.h"

class ARuinsPatrolPoint;
class UAnimSequence;
class UBehaviorTree;
class ULevel;
class ASurvivalGameMode;
class UBlackboardComponent;
class UPointLightComponent;
class ARuinsBossBeam;

// 遭遇系统的跨关卡状态（main 并入）：已被清掉的刷新槽位不能在同一局里重新长出来。
// 放在 WorldSubsystem 而不是 Actor 上：子关卡卸载/重载后状态要能活下来。
UCLASS(meta=(DisplayName="遗迹遭遇状态"))
class WANGYI_API URuinsEncounterState : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    FTimerHandle GridTimer;
    TSet<TWeakObjectPtr<AActor>> GridInvokers;
    TSet<TWeakObjectPtr<class UCharacterMovementComponent>> GridHolds;

    void UpdateGrid();
    TMap<FName,double> LastNear;
    /** 客户端出生区域预加载的网格列表与真实可见进度，供加载界面读取。 */
    TArray<FName> SpawnPreloadGrids;
    int32 SpawnPreloadLoaded = 0;
    int32 SpawnPreloadTotal = 0;
    bool bSpawnPreloadActive = false;
    // Dead route slots stay dead across level streaming. Living slots may reload.
    TSet<FString> DefeatedSlots;
};

// main 并入的遭遇状态机枚举（RuinsEncounterTasks.cpp / 行为树 / 测试都读它，不能改名）
UENUM(BlueprintType, meta=(DisplayName="怪物行动状态"))
enum class ERuinsGuardState : uint8 { Patrol UMETA(DisplayName="巡逻"), Dormant UMETA(DisplayName="潜伏"), Chasing UMETA(DisplayName="追击"), Attacking UMETA(DisplayName="攻击"), Returning UMETA(DisplayName="归位"), Stopped UMETA(DisplayName="已停止") };

UENUM(BlueprintType, meta=(DisplayName="怪物战斗风格"))
enum class ERuinsCombatStyle : uint8 { Stone UMETA(DisplayName="苔石守卫"), Caster UMETA(DisplayName="幽蓝墓卫"), Sentinel UMETA(DisplayName="日轮圣卫"), Warden UMETA(DisplayName="深庭典狱长"), King UMETA(DisplayName="无冕之王") };

/** 怪物攻击表现的单一权威状态；一次复制同时提供序号/阶段/时间，避免多属性组合不一致。 */
USTRUCT()
struct FRuinsAttackPlaybackState
{
    GENERATED_BODY()

    UPROPERTY() int32 Sequence = 0;
    UPROPERTY() bool bAttacking = false;
    UPROPERTY() bool bSpecial = false;
    UPROPERTY() bool bCasting = false;
    /** 0 无，1 前摇，2 攻击生效，3 恢复。 */
    UPROPERTY() uint8 CastPhase = 0;
    UPROPERTY() double StartTime = -1.0;
    UPROPERTY() float Rate = 1.f;
};

UCLASS(Blueprintable)
class WANGYI_API ARuinsPatrolGuard : public AEnemyCharacter
{
    GENERATED_BODY()
public:
    ARuinsPatrolGuard();

    // ==== 刷怪（main 的带预算/上限/伏击路线版本；调用方见 RoleBEncounterTests）====
    // 网格休眠（main 并入）：附近没有玩家时挂起行为树，省下大编队的 Tick 开销。
    bool bGridPaused = false;
    double GridLastActive = 0;
    static int32 Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass,
        ASurvivalGameMode* Mode, int32 SpawnBudget = 2, int32 LevelLimit = 16,
        const TArray<FName>& AmbushRoutes = {});
    // 在一条路线的第 Start 个点上刷一只，并登记槽位/遭遇配置
    static ARuinsPatrolGuard* SpawnOnRoute(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> Class,
        const TArray<ARuinsPatrolPoint*>& Route, int32 Start, const FString& Slot, bool Ambush=false, bool Elite=false);

    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void Died() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
        AController* EventInstigator, AActor* DamageCauser) override;
    virtual void PossessedBy(AController* NewController) override;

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
    // 切回来**不会丢巡逻进度**：巡逻点存在基类 AEnemyCharacter 的 PatrolPoints 里，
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
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float DetourLateralDistance = 160.f;
    UPROPERTY(EditAnywhere, Category="Patrol", meta = (ClampMin = "0")) float DetourCooldownSeconds = 1.5f;

    // 算一个"绕开挡路者"的落脚点：从当前位置朝目标方向横向偏移，再投影到导航网格上。
    // 投影失败（该点不在导航网格上 / 没有导航数据）返回 false，调用方这次就放弃绕行，不要乱走。
    bool ComputeDetourPoint(const FVector& Target, FVector& OutPoint) const;

    // ==== 遭遇状态机（自 main 并入：伏击/精英、追击超距归位、攻击前摇与多段命中）====

    // 敌人被打醒/配置为伏击或精英。精英会一次性抬生命上限与伤害（只应用一次）
    void ConfigureEncounter(bool bInAmbush, bool bInElite);
    // 行为树服务（UBTService_RuinsSense）每帧调用：把感知结果写成黑板快照并推进遭遇状态
    void SenseEncounter(UBlackboardComponent& Board, float DeltaSeconds);
    bool TryBeginStrike(ACombatCharacter* Player);
    bool TickStrike(ACombatCharacter* Player, float DeltaSeconds);
    void EndStrike();
    void RecordMoveFailure(FName Goal, UBlackboardComponent& Board);
    void ClearMoveFailures() { ConsecutiveRecoveries = 0; }
    void FinishReturn(UBlackboardComponent& Board);
    void StopEncounter() { SetEncounterState(ERuinsGuardState::Stopped); }
    float GetStrikeRange() const;
    bool CanSeeTarget(const ACombatCharacter* Target, float Radius) const;

    UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(DisplayName="战斗风格")) ERuinsCombatStyle CombatStyle = ERuinsCombatStyle::Stone;
    UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(DisplayName="普通攻击动画")) TObjectPtr<UAnimSequence> AttackAnimation;
    UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(DisplayName="特殊攻击动画")) TObjectPtr<UAnimSequence> SpecialAnimation;
    UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(DisplayName="施法距离", ClampMin="100")) float CastRange = 1000.f;
    UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(DisplayName="远程保持距离", ClampMin="0")) float KeepDistance = 420.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter", meta=(DisplayName="启用伏击")) bool bAmbush = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter", meta=(DisplayName="精英怪物")) bool bElite = false;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="发现目标半径", ClampMin="0")) float DetectionRadius = 800.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="伏击触发半径", ClampMin="0")) float AmbushRadius = 350.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="最大追击半径", ClampMin="1")) float LeashRadius = 2200.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="追击速度", ClampMin="1")) float ChaseSpeed = 360.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="近战伤害", ClampMin="0")) float MeleeDamage = 12.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="近战距离", ClampMin="1")) float MeleeRange = 150.f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="攻击前摇（秒）", ClampMin="0.1")) float AttackWindup = .45f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="攻击间隔（秒）", ClampMin="0.1")) float AttackInterval = 1.5f;
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="失去视线宽限（秒）", ClampMin="0.1")) float LostSightSeconds = 3.f;
    // 卡住判定时间：给下面的**绕行判定**用（"想走但没动"多久算被挡住）。
    // 2026-12-02 拆开：合并时它同时被"绕行判定"和"移动失败退避"（RecordMoveFailure）用，
    // 而两边原本各有一个同名成员（我们 0.7 / main 2.0）。合成一个之后退避只有 0.7 秒，
    // 行为树失败 → 0.7 秒就重试 → 再失败，日志上看起来就是原地抖动。这里只保留绕行口径。
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="卡住判定时间（秒）", ClampMin="0.1")) float StuckSeconds = 0.7f;
    // 移动失败后的退避时间（main 口径 2.0）：RecordMoveFailure 用它压下一次重试，
    // 避免"失败 → 立刻重试 → 又失败"的高频抖动。
    UPROPERTY(EditAnywhere, Category="Encounter", meta=(DisplayName="移动失败退避（秒）", ClampMin="0.1")) float MoveFailureBackoffSeconds = 2.f;
    UPROPERTY(BlueprintReadOnly, Category="Encounter", meta=(DisplayName="当前行动状态")) ERuinsGuardState EncounterState = ERuinsGuardState::Patrol;
    UPROPERTY(BlueprintReadOnly, Category="Encounter", meta=(DisplayName="脱困次数")) int32 RecoveryCount = 0;
    UPROPERTY(BlueprintReadOnly, Category="Encounter", meta=(DisplayName="已唤醒")) bool bAwakened = false;
    UPROPERTY(BlueprintReadOnly, Category="Encounter", meta=(DisplayName="刷新位置标识")) FString SpawnSlot;
    /** 权威攻击表现状态；客户端用 RepNotify 播放，不参与伤害。 */
    UPROPERTY(ReplicatedUsing=OnRep_AttackPlayback) FRuinsAttackPlaybackState AttackPlayback;
    /** 服务端复制移动速度，客户端据此播放/暂停行走动画。 */
    UPROPERTY(ReplicatedUsing=OnRep_Locomotion) float ReplicatedMoveSpeed = 0.f;
    UFUNCTION() void OnRep_AttackPlayback();
    UFUNCTION() void OnRep_Locomotion();
    UFUNCTION(BlueprintImplementableEvent, Category="Encounter", meta=(DisplayName="攻击开始时")) void OnAttackStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="Encounter", meta=(DisplayName="唤醒时")) void OnAwakened();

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

    // ==== 遭遇状态机内部状态（自 main 并入）====
    bool bEncounterConfigured = false;
    bool bEliteApplied = false;
    FVector HomeLocation = FVector::ZeroVector;
    FVector LastSeenLocation = FVector::ZeroVector;
    float PatrolSpeed = 145.f;
    float LostSightTime = 0.f;
    double NextStrikeTime = 0.;
    double NextMoveTime = 0.;
    FName FailedGoal;
    float AttackTime = 0, RecoveryEnd = 0, ImpactRange = 0;
    int32 AttackNumber = 0, NextImpact = 0;
    bool bCasting = false, bSpecial = false;
    UPROPERTY(EditDefaultsOnly, Category="Combat|BossBeam", meta=(DisplayName="光束半径（厘米）", ClampMin="1", ClampMax="60"))
    float LaserRadius = 13.f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|BossBeam", meta=(DisplayName="单束持续时间（秒）", ClampMin=".04", ClampMax="1.5"))
    float LaserDuration = .32f;
    UPROPERTY() TObjectPtr<class ARuinsBossBeam> Beam;
    UPROPERTY() TObjectPtr<class UPointLightComponent> CastLight;
    void ClearBeam();
    void StartReplicatedAttack();
    void StopReplicatedAttack();
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    TArray<float> ImpactTimes;
    void BeginStrike(ACombatCharacter* Player);
    void ResolveStrike(ACombatCharacter* Player);
    int32 ConsecutiveRecoveries = 0;
    void SetEncounterState(ERuinsGuardState NewState);
};




