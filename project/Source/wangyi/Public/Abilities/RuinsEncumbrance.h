// 系统：角色 / 职责：负重（GAS）组件——按携带重量影响移速与体力消耗 / 信号：无 / 方法：URuinsEncumbranceComponent, ApplyCarriedWeight / 依赖：UActorComponent, URuinsAttributes
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "RuinsEncumbrance.generated.h"

class ACombatCharacter;
class UAbilitySystemComponent;

/**
 * 负重规则与 GAS 效果管理。
 *
 * 三种状态：
 *  - 低于起点阈值：无负重效果，保留普通冲刺消耗与恢复；
 *  - 起点阈值以上、最大惩罚阈值以下：GE_Encumbrance 连续降低移速、提高冲刺消耗倍率；
 *  - 达到最大惩罚阈值：GE_Encumbrance 最大惩罚，并附加 GE_HeavyEncumbranceDrain 周期扣体力。
 *
 * 服务器权威；所有数值可按项目需要配置。客户端只读取复制后的属性和效果结果。
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent, DisplayName="遗迹负重组件"))
class WANGYI_API URuinsEncumbranceComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    URuinsEncumbranceComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** 起始负重阈值（kg）。严格大于该值才应用普通负重惩罚。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|阈值", meta=(DisplayName="起始负重阈值（kg）", ClampMin="0"))
    float WeightThreshold = 30.f;

    /** 最大惩罚阈值（kg）。达到或超过该值附加严重负重周期扣除。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|阈值", meta=(DisplayName="最大惩罚阈值（kg）", ClampMin="0"))
    float HeavyWeightThreshold = 60.f;

    /** 最大惩罚时的移速降低比例：MoveSpeedMultiplier = 1 - MaxSlowPercent * Alpha。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|数值", meta=(DisplayName="最大减速比例", ClampMin="0", ClampMax="1"))
    float MaxSlowPercent = 0.4f;

    /** 冲刺每秒基础消耗；乘以 StaminaDrainMultiplier。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|数值", meta=(DisplayName="冲刺每秒体力消耗", ClampMin="0"))
    float SprintDrainRate = 14.f;

    /** 严重负重时每秒额外体力消耗。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|数值", meta=(DisplayName="严重负重每秒体力消耗", ClampMin="0"))
    float HeavyWeightDrainRate = 5.f;

    /** 周期 GE 的周期（秒），默认 0.1。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|周期", meta=(DisplayName="周期（秒）", ClampMin="0.02"))
    float StaminaPeriod = 0.1f;

    /** 判断“移动中”的最小水平速度。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|规则", meta=(DisplayName="移动判定速度", ClampMin="0"))
    float MinMovingSpeed = 10.f;

    /** 严重负重时静止是否继续扣除额外体力。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|规则", meta=(DisplayName="严重负重静止也扣除"))
    bool bHeavyDrainWhileStationary = true;

    /** 严重负重周期扣除期间是否允许自然恢复。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|规则", meta=(DisplayName="严重负重时允许恢复"))
    bool bAllowRegenWhileHeavy = false;

    /** 冲刺期间是否允许自然恢复。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|规则", meta=(DisplayName="冲刺时允许恢复"))
    bool bAllowRegenWhileSprinting = false;

    /** 是否启用普通冲刺消耗。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="负重|规则", meta=(DisplayName="启用冲刺消耗"))
    bool bAllowSprintDrain = true;

    /** 服务器按实际负重刷新属性与效果。 */
    UFUNCTION(BlueprintCallable, Category="负重", meta=(DisplayName="刷新当前负重"))
    void RefreshCarriedWeight();

    /** 启动常驻的冲刺消耗与体力恢复周期效果（服务器）。 */
    void ApplyPersistentEffects();

    /** 服务器直接应用一个负重值（供背包变化与测试使用）。 */
    UFUNCTION(BlueprintCallable, Category="负重", meta=(DisplayName="应用负重值"))
    void ApplyCarriedWeight(float WeightKg);

    UFUNCTION(BlueprintPure, Category="负重", meta=(DisplayName="当前负重（kg）")) float GetCarriedWeight() const;
    UFUNCTION(BlueprintPure, Category="负重", meta=(DisplayName="负重比例")) float ComputeAlpha(float WeightKg) const;
    UFUNCTION(BlueprintPure, Category="负重", meta=(DisplayName="是否负重")) bool IsEncumbered() const;
    UFUNCTION(BlueprintPure, Category="负重", meta=(DisplayName="是否严重负重")) bool IsHeavy() const;
    UFUNCTION(BlueprintPure, Category="负重", meta=(DisplayName="是否移动中")) bool IsMoving() const;

    /** 只读效果句柄，便于验收与调试；由组件内部维护。 */
    FActiveGameplayEffectHandle EncumbranceHandle;
    FActiveGameplayEffectHandle HeavyDrainHandle;
    FActiveGameplayEffectHandle SprintDrainHandle;
    FActiveGameplayEffectHandle StaminaRegenHandle;

private:
    UFUNCTION() void HandleInventoryChanged();
    FActiveGameplayEffectHandle ApplyEffect(TSubclassOf<UGameplayEffect> EffectClass, bool bPeriodic);
    void RemoveEffect(FActiveGameplayEffectHandle& Handle);
};

/** 普通负重：非周期 Infinite，按当前负重覆盖移速倍率和体力消耗倍率。 */
UCLASS(meta=(DisplayName="遗迹·负重"))
class WANGYI_API URuinsEncumbranceEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsEncumbranceEffect();
};

/** 冲刺周期消耗：每次周期读取最新 StaminaDrainMultiplier。 */
UCLASS(meta=(DisplayName="遗迹·冲刺体力消耗"))
class WANGYI_API URuinsSprintDrainEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsSprintDrainEffect();
};

/** 严重负重周期消耗：仅达到最大惩罚阈值时应用。 */
UCLASS(meta=(DisplayName="遗迹·严重负重体力消耗"))
class WANGYI_API URuinsHeavyDrainEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsHeavyDrainEffect();
};

/** 体力恢复周期效果：由耐力、冲刺状态和严重负重规则共同决定是否生效。 */
UCLASS(meta=(DisplayName="遗迹·体力恢复"))
class WANGYI_API URuinsStaminaRegenEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsStaminaRegenEffect();
};

UCLASS()
class WANGYI_API URuinsSprintDrainExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
        FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};

UCLASS()
class WANGYI_API URuinsHeavyDrainExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
        FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};

UCLASS()
class WANGYI_API URuinsStaminaRegenExecution : public UGameplayEffectExecutionCalculation
{
    GENERATED_BODY()
public:
    virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams,
        FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
