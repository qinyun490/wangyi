// 系统：物品·战斗 / 职责：道具与装备防护的 GameplayEffect（资源恢复、护甲加成） / 信号：无 / 方法：见 URuinsResourceEffect、URuinsArmorEffect / 依赖：UGameplayEffect
#pragma once
#include "GameplayEffect.h"
#include "RuinsItemEffects.generated.h"

class UAbilitySystemComponent;

// One instant spec can restore both resources; damage uses a negative life delta.
UCLASS(meta=(DisplayName="遗迹·生命与体力变化"))
class WANGYI_API URuinsResourceEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsResourceEffect();
    static void Apply(UAbilitySystemComponent& ASC, float HealthDelta, float StaminaDelta);
};

UCLASS(meta=(DisplayName="遗迹·装备防护"))
class WANGYI_API URuinsArmorEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    URuinsArmorEffect();
    static FActiveGameplayEffectHandle Equip(UAbilitySystemComponent& ASC, float Scale, float RegenBonus);
};