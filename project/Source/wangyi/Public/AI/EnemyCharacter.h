// 系统：AI / 职责：敌人角色基类，继承ACombatCharacter，增加感知、行为树、血条UI、战利品金币 / 信号：无 / 方法：BeginPlay, Tick, RefreshHUD, Died, OnPerceptionUpdated, UpdateCurrentEnemy / 依赖：ACombatCharacter, UAIDataAsset, UAIPerceptionComponent
// 挂载场景：关卡中作为AI角色放置
#pragma once

#include "CoreMinimal.h"
#include "Characters/RuinsMapCharacter.h"
#include "UObject/WeakObjectPtr.h"
#include "Perception/AIPerceptionTypes.h"
#include "EnemyCharacter.generated.h"

class UAIDataAsset;
class UAISenseConfig_Sight;
class UAIPerceptionComponent;
class UEnemyHealthWidget;
class AMJPatrolRoute;
class UAnimSequence;
class UWidgetComponent;

UCLASS()
class WANGYI_API AEnemyCharacter : public ACombatCharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = true))
	UAIPerceptionComponent* AIPerceptionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UAISenseConfig_Sight* SightConfig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UWidgetComponent* WidgetComponent;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	int32 GoldReward = 10;

	// 追击时停在离目标多远才开打。近战要贴脸、远程要拉开，所以不能写死——
	// 行为树的移动任务（BTTaskNode_Move）读这个值，各型在构造函数里给自己的数。
	// 写死的话近战怪会停在够不着的距离上对着空气挥砍。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Combat", meta = (ClampMin = "50"))
	float AttackRange = 500.f;

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	float GetPreferredAttackRange() const { return AttackRange; }

	UPROPERTY(EditAnywhere, Category = "AI")
	UAIDataAsset* AICharacterAsset;

	UPROPERTY(EditAnywhere, Category = "UI")
	TSubclassOf<UEnemyHealthWidget> HealthBarWidgetClass;

	// 巡逻队路线：被 MJPatrolSquadSpawner 指定后，Patrol 任务会沿这条路线行进而不是随机游荡；
	// 普通怪留空即可
	UPROPERTY(BlueprintReadOnly, Category = "AI|Patrol")
	TWeakObjectPtr<AMJPatrolRoute> PatrolRoute;

	// 指定巡逻路线（刷怪器在起 AI 之前调用，避免第一帧先跑偏）
	UFUNCTION(BlueprintCallable, Category = "AI|Patrol")
	void AssignPatrolRoute(AMJPatrolRoute* InRoute);

	// ==== 巡逻点路线（2026-12-02 自 ARuinsPatrolGuard 上提，5 种怪共用同一套寻路）====
	// 与上面的样条路线是两套并行机制：
	//   · AMJPatrolRoute  = 样条，给"过境队伍"从地图一侧穿到另一侧用；
	//   · ARuinsPatrolPoint = 路点，给"遗迹里的固定巡逻编队"用（就是原先守卫那套）。
	// 上提之后任意 AEnemyCharacter 都能沿路点巡逻：BTTaskNode_Patrol 的模式 3 读这些成员。
	UPROPERTY(BlueprintReadOnly, Category = "AI|Patrol")
	TArray<TObjectPtr<class ARuinsPatrolPoint>> PatrolPoints;

	// 刷怪器在起 AI 之前调用：给这条路线 + 队伍里的排位（排位决定从第几个点起步，让队员错开成列）
	UFUNCTION(BlueprintCallable, Category = "AI|Patrol")
	void AssignPatrolPoints(const TArray<class ARuinsPatrolPoint*>& InPoints, int32 StartIndex);

	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	bool HasPatrolPoints() const { return PatrolPoints.Num() >= 2; }

	// 当前要去的路点
	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	class ARuinsPatrolPoint* GetPatrolTarget() const;

	// 当前目标路点在这条路线里的序号（日志/调试用；不做路线切换）
	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	int32 GetPatrolTargetIndex() const { return PatrolNextIndex; }

	// 推进到下一个路点（闭环则绕回，开区间则到端点折返）
	UFUNCTION(BlueprintCallable, Category = "AI|Patrol")
	void AdvancePatrolTarget();

	// 直接指定当前目标路点序号（调度器直驱行进时同步进度用，不做闭环折返）
	void SetPatrolTargetIndex(int32 InIndex);

	// ==== 调度器直驱行进（2026-12-21，治"原地打转"）====
	// 边缘过境队非战斗时由 ARuinsSquadDirector 直接摆位：关 CharacterMovement、停 AI 寻路，
	// 行为树 Patrol 节点据此不发 MoveTo；进战后 SetSchedulerDriven(false) 恢复 MOVE_Walking 交回 BT。
	bool IsSchedulerDriven() const { return bSchedulerDriven; }
	void SetSchedulerDriven(bool bInDriven);

	// ==== 编队领队（2026-12-02）====
	// 一支队伍由队头的**侦察型**当领队，其余队员跟着它走（BTTaskNode_Patrol 的跟随模式），
	// 而不是各自沿路线走——这样队伍真的有队头，而不是一群各走各的散兵。
	// 领队死了/被销毁后弱引用失效，跟随者自动退回"沿路线巡逻"，不会原地发呆。
	UPROPERTY(BlueprintReadOnly, Category = "AI|Patrol")
	TWeakObjectPtr<AEnemyCharacter> SquadLeader;

	// 跟随排位：1 = 紧跟领队，2/3… 依次往后（间距 = 排位 × 跟随间距）
	UPROPERTY(BlueprintReadOnly, Category = "AI|Patrol")
	int32 SquadSlot = 0;

	UFUNCTION(BlueprintCallable, Category = "AI|Patrol")
	void AssignSquadLeader(AEnemyCharacter* InLeader, int32 InSlot);

	// 领队还在不在。注意这里**不能只信 TWeakObjectPtr::IsValid()**：
	// 领队被 Destroy() 之后，弱引用在"这一帧还没被清"的窗口里仍可能为真，
	// 跟随者就会朝一具马上要消失的尸体走（表现就是原地不动）。
	// 全局 IsValid() 会连 PendingKill / BeingDestroyed 一起排除。
	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	bool HasSquadLeader() const { return IsValid(SquadLeader.Get()); }

	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	AEnemyCharacter* GetSquadLeader() const { return SquadLeader.Get(); }

	// 当前巡逻路线，没有则返回 nullptr
	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	AMJPatrolRoute* GetPatrolRoute() const { return PatrolRoute.Get(); }

	// 设置视觉感知半径（子类按自己的定位调"看得多远"）
	UFUNCTION(BlueprintCallable, Category = "AI")
	void SetSightRadius(float NewRadius);

	// ==== 朝向与台阶（2026-12-10，实现见 EnemyFacing.cpp）====
	// 口径：移动时面朝速度方向（视野锥也跟着走），战斗中改面朝目标。
	// 此前两个旋转开关都是 false，所以真实移动从不改 Rotation —— 真机表现就是"侧着身子沿墙滑行"。
	UPROPERTY(EditAnywhere, Category = "AI|Facing", meta = (DisplayName = "转向速率（度/秒）", ClampMin = "90", ClampMax = "1080"))
	float TurnRateYaw = 480.f;

	// 战斗中转身插值速度：太小会慢半拍、太大等于瞬转（瞬转会让"绕圈"重新出现）
	UPROPERTY(EditAnywhere, Category = "AI|Facing", meta = (DisplayName = "战斗转向插值速度", ClampMin = "0.1"))
	float CombatFacingInterpSpeed = 8.f;

	// 台阶容错：默认 45cm 过不了常见的 40cm 踏步，真机就卡在楼梯前（需求方 2026-12-10 指定 65cm）
	UPROPERTY(EditAnywhere, Category = "AI|Movement", meta = (DisplayName = "最大台阶高度（厘米）", ClampMin = "0"))
	float StepHeightCm = 65.f;

	/** 构造函数里调用：把"移动朝向 / 转向速率 / 台阶容错"一次性配到 CharacterMovement 上 */
	void ApplyMovementFacingDefaults();

	/** 每帧调用：战斗中面朝目标（临时关掉 bOrientRotationToMovement），脱战恢复"面朝速度方向" */
	void UpdateCombatFacing(float DeltaTime);

	/** 朝某个 Yaw 平滑转一步（带死区；朝向到位后不再写世界变换，避免每帧弄脏 nav octree） */
	void ApplyYawTowards(float TargetYaw, float Step);

	/** 转身累计器：FacingUpdateInterval 秒才真正转一次（10Hz 节流，见 EnemyFacing.cpp） */
	float FacingAccumulator = 0.f;

	// 转向死区（度）：误差小于它就不转。别设太小 —— 每帧 SetActorRotation 会让胶囊的世界变换
	// 一直标脏，而胶囊参与导航，实测会把帧均值从 20~50ms 推到 100~160ms。
	UPROPERTY(EditAnywhere, Category = "AI|Facing", meta = (DisplayName = "转向死区（度）", ClampMin = "0.5"))
	float FacingDeadZoneDegrees = 2.f;

	/** 开火 / 近战前把身体转向目标（只改 Yaw） */
	UFUNCTION(BlueprintCallable, Category = "AI|Facing")
	void FaceTargetYaw(AActor* Target);

	/** 卡顿分诊开关落到组件上（从 BeginPlay 拆出，实现见 EnemyTriage.cpp） */
	void ApplyTriageFlags();

	
	
	TArray<TWeakObjectPtr<AActor>> PerceivedEnemies;
	TWeakObjectPtr<AActor> CurrentEnemy;
	

	FVector LastLocation = FVector::ZeroVector;
	bool bHasLastLocation = false;

	float CurrentYawOffset = 0.0f;
	float CurrentPitchOffset = 0.0f;
	float AimoffsetTimer = 0.0f;
	int32 BurstShotsFired = 0;
	float BurstCooldownTimer = 0.0f;

public:
	AEnemyCharacter();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	// 2026-12-30 性能：同类怪注册表（BeginPlay 登记 / EndPlay 注销；版本号变了才重建缓存，避免每帧 TActorIterator）
	static const TArray<TWeakObjectPtr<AEnemyCharacter>>& GetRegistry() { return Registry; }
	static uint64 GetRegistryVersion() { return RegistryVersion; }
	static TArray<TWeakObjectPtr<AEnemyCharacter>> Registry;
	static uint64 RegistryVersion;
	virtual void Died() override;
	UFUNCTION()
	void OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	void UpdateCurrentEnemy();

	// ==== 死亡动画（2026-11-16 从 main 接入）====
	// 敌人不是"一死就消失"：先播死亡动画，播完才由 FinishDeath() 销毁。
	// 死亡起点用服务器时间并复制给客户端，两端播的是同一段动画、同一进度。
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Death")
	TObjectPtr<UAnimSequence> DeathAnimation;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 是否已进入死亡流程（死亡起点已置）。派生类用它决定"还要不要继续播行走/攻击动作"
	bool IsDying() const { return DeathStart >= 0.0; }

	// 开火前播一段攻击动作。基类什么都不做；AMJEnemyBase 用 AttackAnimations 池实现（单节点动画，不依赖 AnimBP）。
	virtual void PlayAttackAnimation() {}

protected:
	// 不立即 Destroy()，而是按动画时长挂一个定时器，等播完再交给 Super 收尾
	virtual void FinishDeath() override;

private:
	// 巡逻点路线的进度（自守卫上提；不复制，纯服务器侧寻路状态）
	int32 PatrolNextIndex = 0;
	int32 PatrolDirection = 1;
	// 闭环：走到最后一个点绕回第一个；否则到端点折返
	bool bPatrolClosedLoop = true;
	// 调度器直驱标记（见 SetSchedulerDriven）
	bool bSchedulerDriven = false;

	UPROPERTY(ReplicatedUsing=OnRep_DeathStart)
	double DeathStart = -1.0;

	UFUNCTION()
	void OnRep_DeathStart();

	FTimerHandle DeathFinishTimer;

	// 看门狗截止时间（自 main 并入）：定时器万一在一次投递中连发，也不会把动画播一半的
	// 尸体提前销毁——超过这个时间点才无条件收尾。
	double DeathCleanupDeadline = 0.0;

	// 定时轮询：动画真的播到头（或本机是专用服务器）才允许销毁
	void CheckDeathPlayback();
};
