#pragma once

#include "AI/EnemyCharacter.h"
#include "Subsystems/WorldSubsystem.h"
#include "RuinsPatrolGuard.generated.h"

class ARuinsPatrolPoint;
class UAnimSequence;
class UBehaviorTree;
class ASurvivalGameMode;
class UBlackboardComponent;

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

UCLASS(Blueprintable, meta=(DisplayName="遗迹巡逻怪物"))
class WANGYI_API ARuinsPatrolGuard : public AEnemyCharacter
{
    GENERATED_BODY()
public:
    ARuinsPatrolGuard();
    bool bGridPaused=false;
    double GridLastActive=0;
    static ARuinsPatrolGuard* SpawnOnRoute(ULevel* Level,TSubclassOf<ARuinsPatrolGuard> Class,
        const TArray<ARuinsPatrolPoint*>& Route,int32 Start,const FString& Slot,bool Ambush=false,bool Elite=false);
    UPROPERTY(EditDefaultsOnly, Category="战斗", meta=(DisplayName="战斗风格")) ERuinsCombatStyle CombatStyle = ERuinsCombatStyle::Stone;
    UPROPERTY(EditDefaultsOnly, Category="战斗", meta=(DisplayName="普通攻击动画")) TObjectPtr<UAnimSequence> AttackAnimation;
    UPROPERTY(EditDefaultsOnly, Category="战斗", meta=(DisplayName="特殊攻击动画")) TObjectPtr<UAnimSequence> SpecialAnimation;
    UPROPERTY(EditDefaultsOnly, Category="战斗", meta=(DisplayName="施法距离", ClampMin="100")) float CastRange=1000.f;
    UPROPERTY(EditDefaultsOnly, Category="战斗", meta=(DisplayName="远程保持距离", ClampMin="0")) float KeepDistance=420.f;
    static int32 Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass,
        ASurvivalGameMode* Mode, int32 SpawnBudget = 2, int32 LevelLimit = 16,
        const TArray<FName>& AmbushRoutes = {});
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void Died() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
        AController* EventInstigator, AActor* DamageCauser) override;
    ARuinsPatrolPoint* GetPatrolTarget() const;
    void AdvancePatrolTarget();
    void ConfigureEncounter(bool bInAmbush, bool bInElite);
    virtual void PossessedBy(AController* NewController) override;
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

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="遭遇", meta=(DisplayName="启用伏击")) bool bAmbush = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="遭遇", meta=(DisplayName="精英怪物")) bool bElite = false;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="发现目标半径", ClampMin="0")) float DetectionRadius = 800.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="伏击触发半径", ClampMin="0")) float AmbushRadius = 350.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="最大追击半径", ClampMin="1")) float LeashRadius = 2200.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="追击速度", ClampMin="1")) float ChaseSpeed = 360.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="近战伤害", ClampMin="0")) float MeleeDamage = 12.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="近战距离", ClampMin="1")) float MeleeRange = 150.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="攻击前摇（秒）", ClampMin="0.1")) float AttackWindup = .45f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="攻击间隔（秒）", ClampMin="0.1")) float AttackInterval = 1.5f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="失去视线宽限（秒）", ClampMin="0.1")) float LostSightSeconds = 3.f;
    UPROPERTY(EditAnywhere, Category="遭遇", meta=(DisplayName="卡住判定时间（秒）", ClampMin="0.5")) float StuckSeconds = 2.f;
    UPROPERTY(BlueprintReadOnly, Category="遭遇", meta=(DisplayName="当前行动状态")) ERuinsGuardState EncounterState = ERuinsGuardState::Patrol;
    UPROPERTY(BlueprintReadOnly, Category="遭遇", meta=(DisplayName="脱困次数")) int32 RecoveryCount = 0;
    UPROPERTY(BlueprintReadOnly, Category="遭遇", meta=(DisplayName="已唤醒")) bool bAwakened = false;
    UPROPERTY(BlueprintReadOnly, Category="遭遇", meta=(DisplayName="刷新位置标识")) FString SpawnSlot;
    /** 权威攻击表现状态；客户端用 RepNotify 播放，不参与伤害。 */
    UPROPERTY(ReplicatedUsing=OnRep_AttackPlayback) FRuinsAttackPlaybackState AttackPlayback;
    /** 服务端复制移动速度，客户端据此播放/暂停行走动画。 */
    UPROPERTY(ReplicatedUsing=OnRep_Locomotion) float ReplicatedMoveSpeed = 0.f;
    UFUNCTION() void OnRep_AttackPlayback();
    UFUNCTION() void OnRep_Locomotion();
    UFUNCTION(BlueprintImplementableEvent, Category="遭遇", meta=(DisplayName="攻击开始时")) void OnAttackStarted();
    UFUNCTION(BlueprintImplementableEvent, Category="遭遇", meta=(DisplayName="唤醒时")) void OnAwakened();

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="巡逻", meta=(DisplayName="巡逻与战斗行为树")) TObjectPtr<UBehaviorTree> PatrolTree;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="巡逻", meta=(DisplayName="怪物骨骼网格体")) TObjectPtr<USkeletalMesh> MonsterMesh;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="巡逻", meta=(DisplayName="行走动画")) TObjectPtr<UAnimSequence> WalkAnimation;
private:
    UPROPERTY() TArray<TObjectPtr<ARuinsPatrolPoint>> Points;
    int32 NextPoint = 0;
    int32 Direction = 1;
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
    UPROPERTY(EditDefaultsOnly, Category="战斗|首领激光", meta=(DisplayName="光束半径（厘米）", ClampMin="1", ClampMax="60"))
    float LaserRadius = 13.f;
    UPROPERTY(EditDefaultsOnly, Category="战斗|首领激光", meta=(DisplayName="单束持续时间（秒）", ClampMin=".04", ClampMax="1.5"))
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




