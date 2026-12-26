// 系统：AI / 职责：5 种怪物类型的共同基类——占位体（头/躯干/四肢独立碰撞体）、按部位倍率结算伤害、从数据资产套用数值 / 信号：无 / 方法：TakeDamage, GetPartForComponent, GetPartForHit, ApplyEnemyData / 依赖：AEnemyCharacter, UEnemyData, MJEnemyTypes
// 挂载场景：作为 AMJEnemy_Basic/Ranged/Support/Scout/Heavy 的父类；蓝图子类填 EnemyData 与武器
#pragma once

#include "CoreMinimal.h"
#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolGuard.h"
#include "Data/MJEnemyTypes.h"
#include "MJEnemyBase.generated.h"

class UEnemyData;
class UStaticMeshComponent;
class USkeletalMesh;
class UAnimSequence;
class UPointLightComponent;
class AAIController;

/**
 * 怪物基类。
 *
 * 部位伤害：受击时先确定"打中哪个部位"，再乘该部位的受伤倍率（头2.0/躯干1.0/其他0.7）。
 * 没有护甲/穿甲分级——同一套倍率对所有类型生效，耐久只由生命上限决定。
 *
 * 占位体阶段用三个基础几何体当部位碰撞体（头=球、躯干=方盒、四肢=圆柱）；
 * 美术资产到位后换成骨骼插槽 / 物理材质，判定逻辑不用改——只要组件标签仍是
 * Part_Head / Part_Torso / Part_Limb 即可。
 */
UCLASS()
class WANGYI_API AMJEnemyBase : public AEnemyCharacter
{
	GENERATED_BODY()

public:
	AMJEnemyBase();

	// 这一型的数据资产：血量/移速/视听/各部位受伤倍率/武器/掉落
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	UEnemyData* EnemyData;

	// ==== 占位体部位（各自独立碰撞体，便于按部位判定）====
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Body")
	UStaticMeshComponent* HeadPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Body")
	UStaticMeshComponent* TorsoPart;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Body")
	UStaticMeshComponent* LimbPart;

	// 是否已经发现过玩家。用于"发现玩家后"的一次性行为（远程型首发即射、侦察型射信号箭）
	UPROPERTY(BlueprintReadOnly, Category = "Enemy")
	bool bHasSpottedPlayer = false;

	// 子类行为钩子：每帧调用，bJustSpotted = 这一帧刚刚发现玩家
	virtual void TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted);

	// 取当前武器（可能为空）
	UFUNCTION(BlueprintPure, Category = "Enemy")
	class AWeapon_Base* GetCurrentWeapon() const { return CurrentWeapon; }

	// 变体伤害倍率：强力型的近战/远程"巨量伤害"覆写它，避免改共享的武器数据资产
	virtual float GetVariantDamageMultiplier() const { return 1.0f; }

	// ==== 移速（2026-12-07 治"怪物移动速度太快"）====
	// 工程里改怪移速的地方不止一处（数据资产、侦察突进倍率、波次强化倍率、潮汐阶段倍率…），
	// 而**没有任何上限兜底**：任何一处 `*=` 都能把移速推到离谱值，观感就是"怪物突然变快"。
	// 这里给一个统一入口 + 上限夹紧：**所有改怪移速的地方都必须走 ApplyWalkSpeed**。
	// 默认 500 比侦察型的基础 600 还低 —— 按需求方"太快"的口径收紧（侦察型也会被收到 500）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Move", meta = (DisplayName = "移速上限（厘米/秒）", ClampMin = "0"))
	float MaxWalkSpeedCap = 500.f;

	/** 统一移速入口：夹到 [0, 上限]，被夹住时打一条 Warn（"同型 + 同目标值"只报一次）。
	    CapOverride <= 0 → 用本类 MaxWalkSpeedCap；> 0 → 用调用方给的"本次上限"
	    （侦察型的"射完突进"就用它自己的 ChargeSpeedCap，否则会被常规上限抹平）。 */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Move", meta = (DisplayName = "套用移速（含上限夹紧）"))
	void ApplyWalkSpeed(float Desired, float CapOverride = -1.f);

	/** 纯函数版夹紧（不起世界也能测，Wangyi.AI.EnemyMoveSpeed 用它） */
	static float ClampWalkSpeed(float Desired, float Cap);

	// ==== 近战：让"贴脸"的怪也有主动攻击手段（2026-12-02）====
	// 之前工程里唯一的近战手段是 ARuinsPatrolGuard::BeginStrike/TickStrike/ResolveStrike，
	// 它绑死在守卫自己的 CombatStyle / ImpactTimes / ARuinsBossBeam 上，五种怪一个都用不了；
	// 于是远程/支援型被玩家贴到脸上时只会继续"对射"或者干站着 —— 真机上就是"怪物不会攻击"。
	// 这里在基类补一套最朴素的近战，五种怪自动继承。**不改 BT_MJEnemy**（二进制资产，改不了）：
	// 判定挂在已有的 UBTTaskNode_Fire 里，近距离优先砍、远了照旧开火。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Melee", meta = (DisplayName = "近战距离（厘米）", ClampMin = "0"))
	float MeleeRange = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Melee", meta = (DisplayName = "近战伤害", ClampMin = "0"))
	float MeleeDamage = 25.f;

	// 前摇：挥出去到真正结算伤害的间隔（给对方反应时间，也让动作看得出来）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Melee", meta = (DisplayName = "近战前摇（秒）", ClampMin = "0"))
	float MeleeWindup = 0.35f;

	// 冷却：两次近战之间的最短间隔
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Melee", meta = (DisplayName = "近战间隔（秒）", ClampMin = "0"))
	float MeleeInterval = 1.2f;

	// 目标是否在近战范围内、且冷却已好、且目标还能吃伤害。
	// MeleeRange <= 0 表示这一型不近战（支援型就是这么配的）。
	UFUNCTION(BlueprintPure, Category = "Enemy|Melee")
	bool CanMelee(AActor* Target) const;

	// 真正打一下：面向目标 → 播攻击动作 → 等前摇 → 身前 120° 内结算一次伤害。
	// 伤害走 Target->TakeDamage（会自然套上部位倍率，部位按躯干算）。
	UFUNCTION(BlueprintCallable, Category = "Enemy|Melee")
	void PerformMelee(AActor* Target);

	// 纯函数版的距离/冷却判定（不起世界也能测，Wangyi.AI.MeleeAttack 用它）。
	static bool IsMeleeReady(float Distance, float Range, double NowSeconds, double NextTimeSeconds);

	// 受击入口：解析部位并乘上该部位倍率后交给基类扣血。非正伤害直接返回 0（不触发受伤）
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	// 组件 → 部位（靠组件标签）
	UFUNCTION(BlueprintPure, Category = "Enemy|Body")
	EHitPart GetPartForComponent(const UPrimitiveComponent* Component) const;

	// 命中结果 → 部位：优先组件标签，否则按命中点相对胶囊的高度/偏移推断
	UFUNCTION(BlueprintPure, Category = "Enemy|Body")
	EHitPart GetPartForHit(const FHitResult& Hit) const;

	// 把数据资产套到角色上（血量/移速/掉落/武器/感知）
	UFUNCTION(BlueprintCallable, Category = "Enemy")
	void ApplyEnemyData();

	// ==== 型别装备策略（L0 2026-12-16）====
	// 远程型 = 弩（AWeapon_Crossbow）；其余四型（Basic/Scout/Support/Heavy）= 近战（AWeapon_Melee + PerformMelee）。
	// 在 ApplyEnemyData 之后调用，覆盖数据资产里的 WeaponClass/AttackRange；不改 Content 二进制资产。
	void ApplyTypeLoadout();

	/** 本型定位（由 LoadTypeDefaults 的 Type 参数记下，不依赖数据资产存在） */
	EEnemyRole GetEnemyTypeRole() const { return TypeRole; }

	/** 是否只走近战（非远程型）：BTTaskNode_Fire 据此跳过武器开火分支 */
	bool IsMeleeOnly() const { return TypeRole != EEnemyRole::Ranged; }

	// ==== 守卫同款战斗风格（L0 2026-12-26：「巡逻队怪物攻击方式与已有的怪物一致」方案 B）====
	// 五种怪按模型原型映射到关卡守卫 ARuinsPatrolGuard 的 ERuinsCombatStyle（Basic→Stone、Scout→Caster、
	// Ranged→Sentinel、Heavy→Warden、Support→King），由 BTTaskNode_Fire 驱动 TryBeginStrike/TickStrike/EndStrike：
	// 前摇、多段命中时刻、特殊技（SpecialAnimation）、法术弹 ARuinsSpellBolt、激光 ARuinsBossBeam、蓄力灯颜色，
	// 以及 MeleeDamage/AttackInterval/MeleeRange/CastRange/KeepDistance 等数值都与守卫同一套。
	// 数值来源：守卫 C++ 默认值 + 五个守卫蓝图（BP_苔石守卫/幽蓝墓卫/日轮圣卫/深庭典狱长/无冕之王）的覆盖值。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (DisplayName = "战斗风格"))
	ERuinsCombatStyle CombatStyle = ERuinsCombatStyle::Stone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (DisplayName = "施法距离", ClampMin = "100"))
	float CastRange = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (DisplayName = "远程保持距离", ClampMin = "0"))
	float KeepDistance = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Visual", meta = (DisplayName = "普通攻击动画"))
	TObjectPtr<UAnimSequence> AttackAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Visual", meta = (DisplayName = "特殊攻击动画"))
	TObjectPtr<UAnimSequence> SpecialAnimation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (DisplayName = "光束半径（厘米）", ClampMin = "1", ClampMax = "60"))
	float LaserRadius = 13.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat", meta = (DisplayName = "单束持续时间（秒）", ClampMin = ".04", ClampMax = "1.5"))
	float LaserDuration = .32f;

	// ---- 纯函数规则（不碰世界，自动化测试可直接测；公式逐行对齐守卫）----
	static ERuinsCombatStyle CombatStyleForRole(EEnemyRole Role);
	static void GetCombatStyleDefaults(ERuinsCombatStyle Style, float& OutMeleeDamage, float& OutMeleeRange,
		float& OutAttackWindup, float& OutCastRange, float& OutAttackInterval, float& OutKeepDistance);
	static bool IsHybridStyle(ERuinsCombatStyle Style);
	static bool ShouldUseSpecial(ERuinsCombatStyle Style, bool bHasSpecialAnim, float Distance, float MeleeRange, int32 AttackNumber);
	static bool ShouldCastStrike(ERuinsCombatStyle Style, bool bSpecial);
	static float GetStrikeRangeFor(ERuinsCombatStyle Style, bool bHasSpecialAnim, float InCastRange, float InMeleeRange);
	static float PickStrikeImpactRange(ERuinsCombatStyle Style, bool bSpecial, float InCastRange, float InMeleeRange);
	static TArray<float> BuildStrikeImpactTimes(ERuinsCombatStyle Style, bool bSpecial, bool bAnimPresent, float RecoveryEnd, float AttackWindup);
	static FLinearColor GetCastLightColor(ERuinsCombatStyle Style);

	// 按 TypeRole 落 CombatStyle 与守卫数值（LoadTypeDefaults 调用）
	void ApplyCombatStyleDefaults();

	// ---- 守卫同款攻击流程（BTTaskNode_Fire 每帧驱动）----
	bool CanSeeTarget(const ACombatCharacter* Target, float Radius) const;
	float GetStrikeRange() const;
	bool TryBeginStrike(AActor* Target);
	bool TickStrike(AActor* Target, float DeltaSeconds);
	void EndStrike();
	bool DriveStrikeCombat(class AAIController* AI, AActor* Target, float DeltaSeconds);
	bool IsStrikeActive() const { return bStrikeActive; }
	bool IsStrikeSpecial() const { return bStrikeSpecial; }
	bool IsStrikeCasting() const { return bStrikeCasting; }
	float GetStrikeImpactRange() const { return StrikeImpactRange; }
	float GetStrikeRecoveryEnd() const { return StrikeRecoveryEnd; }
	float GetStrikeAttackTime() const { return StrikeAttackTime; }
	const TArray<float>& GetStrikeImpactTimes() const { return StrikeImpactTimes; }
	UPointLightComponent* GetCastLight() const { return CastLight; }

	// 把角色的视力距离写进感知组件
	UFUNCTION(BlueprintCallable, Category = "Enemy")
	void ApplyPerception();

	// 当前这一型的定位
	UFUNCTION(BlueprintPure, Category = "Enemy")
	EEnemyRole GetRole() const;

	// ==== 各部位受伤倍率 ====
	// 子类在构造函数里给自己的默认值；如果填了 EnemyData，则由数据资产覆盖（方便策划调参）。
	// 放在角色上而不是只放数据资产里，是为了"零资产也能跑"——不依赖编辑器里手建 DataAsset。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float HeadDamageMultiplier = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float TorsoDamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float LimbDamageMultiplier = 0.7f;

	// 取某个部位的受伤倍率
	UFUNCTION(BlueprintPure, Category = "Enemy|Damage")
	float GetDamageMultiplierForPart(EHitPart Part) const;

	// ==== 感知（视力与听力分开）====
	// 和受伤倍率一样放在角色上：子类构造函数即可自带数值，零资产也能跑；填了 EnemyData 则由资产覆盖。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Perception", meta = (ClampMin = "0"))
	float SightRadius = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Perception", meta = (ClampMin = "0"))
	float HearingRadius = 800.f;

	// ==== 模型与动画（2026-11-16 接入遗迹怪物模型）====
	// 模型没填时，怪物就是三个占位几何体（头=球/躯干=方盒/四肢=圆柱）。
	// 模型一旦填上，占位体转为"不可见判定体"：隐藏，但标签与碰撞照旧——
	// 所以部位倍率规则一行都不用改（正是本类头部注释预告的"美术到位后不用改判定"）。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Visual")
	TObjectPtr<USkeletalMesh> MonsterMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Visual")
	TObjectPtr<UAnimSequence> WalkAnimation;

	// 攻击动作池：开火时轮流播一段，播完自动回到行走循环
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Visual")
	TArray<TObjectPtr<UAnimSequence>> AttackAnimations;

	// 开火前播一段攻击动作（由 BTTaskNode_Fire 调用）
	virtual void PlayAttackAnimation() override;

	virtual void Died() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 最近一次受击的部位与结算明细（供 HUD/调试显示这次打中的部位倍率）
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Body")
	EHitPart LastHitPart = EHitPart::Torso;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Body")
	float LastHitMultiplier = 1.0f;

	// 事件：记录这一击命中的部位倍率。
	// 名字沿用 OnDamageDeflected 以免断蓝图引用——现在不是"弹开"（已经没有 0 伤害分支），
	// 只是把这次打中的部位倍率交给表现层。
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Body")
	void OnDamageDeflected(EHitPart Part, float Multiplier, const FVector& ImpactPoint);

	/** 是否被 AI 移动 LOD 冻结（远处不移动）。公开给编队看门狗用 */
	bool IsLODFrozen() const { return bLODFrozen; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	// 一次性把这一型的"默认资产"挂上：模型/行走/死亡/攻击动画（/Game/Monsters/Ruins/<MonsterFolder>/）
	// ＋ 数值资产 DA_Enemy_<Type> ＋ AI 参数 DA_AI_<Type>（/Game/Data/）。
	// 路径写死、一定会用到 → 引用期加载（§6.4）；资产不在只打警告，不会崩（保留了"零资产也能跑"）。
	void LoadTypeDefaults(const TCHAR* Type, const TCHAR* MonsterFolder, const TCHAR* AttackA, const TCHAR* AttackB = nullptr);

	// 循环播行走动画（单节点动画，不依赖动画蓝图）
	void StartWalkAnimation();

	// 攻击动作播完回到行走循环；死亡中不回来，避免"尸体重新走起来"
	void RestoreWalkAnimation();

	// 按实际移动速度配行走动画速率（调度器直驱时 GetVelocity() 恒为 0，需按位移估算）
	void UpdateWalkAnimationRate(float DeltaSeconds);
	float WalkBaseRate = 1.f;
	float WalkSpeedEstimate = 0.f;
	double WalkSampleTime = -1.0;
	FVector WalkSampleLocation = FVector::ZeroVector;

	FTimerHandle AttackAnimTimer;
	int32 NextAttackAnimation = 0;

	// AI 移动 LOD 冻结状态（2026-12-10）：看门狗据此跳过"卡住"判定，否则冻结的队伍会被当成卡住而挨个换路点
	bool bLODFrozen = false;

	// 造一个部位碰撞体（占位几何体 + 标签 + 位置/尺寸）
	void SetupBodyPart(UStaticMeshComponent* Part, const TCHAR* MeshPath, const TCHAR* Tag, const FVector& RelativeLocation, const FVector& RelativeScale);

private:
	// ==== 守卫同款攻击状态（2026-12-26）====
	void BeginStrike(ACombatCharacter* Player);
	void ResolveStrike(ACombatCharacter* Player);
	void ClearStrikeBeam();
	void UpdateStrikeApproach(class AAIController* AI, AActor* Target, float DeltaSeconds);

	bool bStrikeActive = false;
	bool bStrikeSpecial = false;
	bool bStrikeCasting = false;
	float StrikeAttackTime = 0.f;
	float StrikeRecoveryEnd = 0.f;
	float StrikeImpactRange = 0.f;
	int32 StrikeAttackNumber = 0;
	int32 StrikeNextImpact = 0;
	double NextStrikeTime = 0.0;
	TArray<float> StrikeImpactTimes;
	UPROPERTY() TObjectPtr<class ARuinsBossBeam> StrikeBeam;
	UPROPERTY() TObjectPtr<UPointLightComponent> CastLight;
	float ChaseLastDistance = 0.f;
	double ChaseLastProgressTime = 0.0;
	double ChaseNextRetreatTime = 0.0;

	// 前摇结束后真正结算这一下（PerformMelee 用定时器排到 MeleeWindup 之后）
	void ResolveMeleeHit(AActor* Target);

	// 下一次允许近战的时刻（世界时间，秒）
	double NextMeleeTime = 0.0;

	// 本型定位（LoadTypeDefaults 按 Type 字符串记下）：ApplyTypeLoadout / IsMeleeOnly 用
	EEnemyRole TypeRole = EEnemyRole::Basic;
};
