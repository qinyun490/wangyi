#include "Abilities/RuinsEncumbrance.h"

#include "Abilities/RuinsAttributes.h"
#include "AbilitySystemComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "GameplayEffect.h"
#include "Inventory/InventoryComponent.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EncSpeedDelta, "Data.Encumbrance.SpeedDelta");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_EncDrainDelta, "Data.Encumbrance.DrainDelta");

namespace
{
    FGameplayModifierInfo EncumbranceModifier(FGameplayAttribute Attribute, FGameplayTag Tag)
    {
        FGameplayModifierInfo Modifier;
        Modifier.Attribute = Attribute;
        Modifier.ModifierOp = EGameplayModOp::Additive;
        FSetByCallerFloat Magnitude;
        Magnitude.DataTag = Tag;
        Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
        return Modifier;
    }

    URuinsEncumbranceComponent* EncumbranceOf(const FGameplayEffectCustomExecutionParameters& Params)
    {
        UAbilitySystemComponent* ASC = Params.GetTargetAbilitySystemComponent();
        ACombatCharacter* Character = ASC ? Cast<ACombatCharacter>(ASC->GetOwnerActor()) : nullptr;
        return Character ? Character->FindComponentByClass<URuinsEncumbranceComponent>() : nullptr;
    }

    void AddStamina(FGameplayEffectCustomExecutionOutput& Out, float Delta)
    {
        if (FMath::IsNearlyZero(Delta)) return;
        Out.AddOutputModifier(FGameplayModifierEvaluatedData(
            URuinsAttributes::GetStaminaAttribute(), EGameplayModOp::Additive, Delta));
    }

    void ConfigurePeriodic(UGameplayEffect& Effect, TSubclassOf<UGameplayEffectExecutionCalculation> Calculation)
    {
        Effect.DurationPolicy = EGameplayEffectDurationType::Infinite;
        Effect.Period.Value = 0.1f;
        // 首次应用立即结算一次，之后按周期继续；周期本身不变。
        Effect.bExecutePeriodicEffectOnApplication = true;
        FGameplayEffectExecutionDefinition& Execution = Effect.Executions.AddDefaulted_GetRef();
        Execution.CalculationClass = Calculation;
    }
}

URuinsEncumbranceComponent::URuinsEncumbranceComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void URuinsEncumbranceComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;

    if (UInventoryComponent* Inventory = GetOwner()->FindComponentByClass<UInventoryComponent>())
        Inventory->OnInventoryChanged.AddDynamic(this, &URuinsEncumbranceComponent::HandleInventoryChanged);

    ApplyPersistentEffects();
    RefreshCarriedWeight();
}

void URuinsEncumbranceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UInventoryComponent* Inventory = GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr)
        Inventory->OnInventoryChanged.RemoveAll(this);
    if (const ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner()))
    {
        if (UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent())
        {
            for (FActiveGameplayEffectHandle* Handle : {&EncumbranceHandle, &HeavyDrainHandle, &SprintDrainHandle, &StaminaRegenHandle})
                if (Handle->IsValid()) ASC->RemoveActiveGameplayEffect(*Handle);
        }
    }
    Super::EndPlay(EndPlayReason);
}

void URuinsEncumbranceComponent::HandleInventoryChanged()
{
    RefreshCarriedWeight();
}

void URuinsEncumbranceComponent::ApplyPersistentEffects()
{
    ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner());
    if (!Character || !Character->GetAbilitySystemComponent()) return;

    if (!SprintDrainHandle.IsValid())
        SprintDrainHandle = ApplyEffect(URuinsSprintDrainEffect::StaticClass(), true);
    if (!StaminaRegenHandle.IsValid())
        StaminaRegenHandle = ApplyEffect(URuinsStaminaRegenEffect::StaticClass(), true);
}

FActiveGameplayEffectHandle URuinsEncumbranceComponent::ApplyEffect(TSubclassOf<UGameplayEffect> EffectClass, bool bPeriodic)
{
    ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner());
    UAbilitySystemComponent* ASC = Character ? Character->GetAbilitySystemComponent() : nullptr;
    if (!ASC || !EffectClass) return FActiveGameplayEffectHandle();

    FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
    Context.AddSourceObject(this);
    FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(EffectClass, 1.f, Context);
    if (!Spec.IsValid()) return FActiveGameplayEffectHandle();

    if (bPeriodic)
    {
        Spec.Data->Period = FMath::Max(0.02f, StaminaPeriod);
    }
    else
    {
        const float Alpha = ComputeAlpha(GetCarriedWeight());
        Spec.Data->SetSetByCallerMagnitude(TAG_EncSpeedDelta, -MaxSlowPercent * Alpha);
        Spec.Data->SetSetByCallerMagnitude(TAG_EncDrainDelta, Alpha);
    }
    return ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

void URuinsEncumbranceComponent::RemoveEffect(FActiveGameplayEffectHandle& Handle)
{
    if (!Handle.IsValid()) return;
    if (const ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner()))
    {
        if (UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent())
            ASC->RemoveActiveGameplayEffect(Handle);
    }
    Handle = FActiveGameplayEffectHandle();
}

void URuinsEncumbranceComponent::RefreshCarriedWeight()
{
    if (const UInventoryComponent* Inventory = GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr)
    {
        auto* Player=Cast<ARuinsMapCharacter>(GetOwner());
        ApplyCarriedWeight(FMath::Max(0.f,Inventory->GetCarriedWeight()-(Player?Player->CarryBonus:0.f)));
    }
}

void URuinsEncumbranceComponent::ApplyCarriedWeight(float WeightKg)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner());
    UAbilitySystemComponent* ASC = Character ? Character->GetAbilitySystemComponent() : nullptr;
    // 组件的 BeginPlay 可能早于角色把 URuinsAttributes 注册进 ASC（InitializeVitals 在
    // PostInitializeComponents 里跑，但测试等场景会手动派发 BeginPlay），此时写基础值会触发
    // GAS 的 "Unable to get attribute set" ensure。属性集没就绪就跳过这一轮，背包变化会再次刷新。
    if (!ASC || !ASC->GetSet<URuinsAttributes>()) return;

    const float Weight = FMath::Max(0.f, WeightKg);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetCarriedWeightAttribute(), Weight);

    // 普通负重只在严格超过起点阈值时应用；非周期效果，重量变化时安全重建。
    if (Weight > WeightThreshold)
    {
        RemoveEffect(EncumbranceHandle);
        EncumbranceHandle = ApplyEffect(URuinsEncumbranceEffect::StaticClass(), false);
    }
    else
    {
        RemoveEffect(EncumbranceHandle);
    }

    // 严重负重周期效果只在跨过最大惩罚阈值时创建；仍处于严重负重时不重建，避免反复拾取重置周期。
    if (Weight >= HeavyWeightThreshold)
    {
        if (!HeavyDrainHandle.IsValid())
            HeavyDrainHandle = ApplyEffect(URuinsHeavyDrainEffect::StaticClass(), true);
    }
    else
    {
        RemoveEffect(HeavyDrainHandle);
    }
}

float URuinsEncumbranceComponent::GetCarriedWeight() const
{
    const ACombatCharacter* Character = Cast<ACombatCharacter>(GetOwner());
    const URuinsAttributes* Vitals = Character ? Character->GetVitals() : nullptr;
    return Vitals ? Vitals->GetCarriedWeight() : 0.f;
}

float URuinsEncumbranceComponent::ComputeAlpha(float WeightKg) const
{
    if (HeavyWeightThreshold <= WeightThreshold) return WeightKg > WeightThreshold ? 1.f : 0.f;
    return FMath::Clamp((WeightKg - WeightThreshold) / (HeavyWeightThreshold - WeightThreshold), 0.f, 1.f);
}

bool URuinsEncumbranceComponent::IsEncumbered() const
{
    return GetCarriedWeight() > WeightThreshold;
}

bool URuinsEncumbranceComponent::IsHeavy() const
{
    return GetCarriedWeight() >= HeavyWeightThreshold;
}

bool URuinsEncumbranceComponent::IsMoving() const
{
    return GetOwner() && GetOwner()->GetVelocity().SizeSquared2D() > FMath::Square(MinMovingSpeed);
}

void URuinsSprintDrainExecution::Execute_Implementation(
    const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    const URuinsEncumbranceComponent* Encumbrance = EncumbranceOf(ExecutionParams);
    if (!Encumbrance || !Encumbrance->bAllowSprintDrain) return;
    const AMyCharacter* Character = Cast<AMyCharacter>(Encumbrance->GetOwner());
    const URuinsAttributes* Vitals = Character ? Character->GetVitals() : nullptr;
    if (!Vitals || !Character->IsSprinting() || !Encumbrance->IsMoving() || Vitals->GetStamina() <= 0.f) return;

    const float Rate = Encumbrance->SprintDrainRate * Vitals->GetStaminaDrainMultiplier();
    AddStamina(OutExecutionOutput, -Rate * Encumbrance->StaminaPeriod);
}

void URuinsHeavyDrainExecution::Execute_Implementation(
    const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    const URuinsEncumbranceComponent* Encumbrance = EncumbranceOf(ExecutionParams);
    if (!Encumbrance || !Encumbrance->IsHeavy()) return;
    if (!Encumbrance->bHeavyDrainWhileStationary && !Encumbrance->IsMoving()) return;
    AddStamina(OutExecutionOutput, -Encumbrance->HeavyWeightDrainRate * Encumbrance->StaminaPeriod);
}

void URuinsStaminaRegenExecution::Execute_Implementation(
    const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    const URuinsEncumbranceComponent* Encumbrance = EncumbranceOf(ExecutionParams);
    if (!Encumbrance) return;
    const AMyCharacter* Character = Cast<AMyCharacter>(Encumbrance->GetOwner());
    const URuinsAttributes* Vitals = Character ? Character->GetVitals() : nullptr;
    if (!Vitals || Vitals->GetStamina() >= Vitals->GetMaxStamina()) return;
    if (Character->IsSprinting() && !Encumbrance->bAllowRegenWhileSprinting) return;
    if (Encumbrance->IsHeavy() && !Encumbrance->bAllowRegenWhileHeavy) return;

    const float Rate = Vitals->GetStaminaRegen();
    if (Rate <= 0.f) return;
    AddStamina(OutExecutionOutput, Rate * Encumbrance->StaminaPeriod);
}

URuinsEncumbranceEffect::URuinsEncumbranceEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    Modifiers.Add(EncumbranceModifier(URuinsAttributes::GetMoveSpeedMultiplierAttribute(), TAG_EncSpeedDelta));
    Modifiers.Add(EncumbranceModifier(URuinsAttributes::GetStaminaDrainMultiplierAttribute(), TAG_EncDrainDelta));
}

URuinsSprintDrainEffect::URuinsSprintDrainEffect()
{
    ConfigurePeriodic(*this, URuinsSprintDrainExecution::StaticClass());
}

URuinsHeavyDrainEffect::URuinsHeavyDrainEffect()
{
    ConfigurePeriodic(*this, URuinsHeavyDrainExecution::StaticClass());
}

URuinsStaminaRegenEffect::URuinsStaminaRegenEffect()
{
    ConfigurePeriodic(*this, URuinsStaminaRegenExecution::StaticClass());
}
