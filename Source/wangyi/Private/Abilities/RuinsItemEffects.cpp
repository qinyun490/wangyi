#include "Abilities/RuinsItemEffects.h"
#include "Abilities/RuinsAttributes.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemHealth, "Data.Item.Health");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ItemStamina, "Data.Item.Stamina");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ArmorScale, "Data.Gear.DamageScale");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_GearRegen, "Data.Gear.StaminaRegen");

namespace
{
FGameplayModifierInfo ItemModifier(FGameplayAttribute Attribute, EGameplayModOp::Type Op, FGameplayTag Tag)
{
    FGameplayModifierInfo Modifier;
    Modifier.Attribute = Attribute;
    Modifier.ModifierOp = Op;
    FSetByCallerFloat Magnitude;
    Magnitude.DataTag = Tag;
    Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
    return Modifier;
}
}
URuinsResourceEffect::URuinsResourceEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Instant;
    Modifiers.Add(ItemModifier(URuinsAttributes::GetHealthAttribute(), EGameplayModOp::Additive, TAG_ItemHealth));
    Modifiers.Add(ItemModifier(URuinsAttributes::GetStaminaAttribute(), EGameplayModOp::Additive, TAG_ItemStamina));
}
void URuinsResourceEffect::Apply(UAbilitySystemComponent& ASC, float HealthDelta, float StaminaDelta)
{
    auto Spec = ASC.MakeOutgoingSpec(StaticClass(), 1.f, ASC.MakeEffectContext());
    Spec.Data->SetSetByCallerMagnitude(TAG_ItemHealth, HealthDelta);
    Spec.Data->SetSetByCallerMagnitude(TAG_ItemStamina, StaminaDelta);
    ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
}
URuinsArmorEffect::URuinsArmorEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    Modifiers.Add(ItemModifier(URuinsAttributes::GetDamageScaleAttribute(), EGameplayModOp::MultiplyCompound, TAG_ArmorScale));
    Modifiers.Add(ItemModifier(URuinsAttributes::GetStaminaRegenAttribute(), EGameplayModOp::Additive, TAG_GearRegen));
}
FActiveGameplayEffectHandle URuinsArmorEffect::Equip(UAbilitySystemComponent& ASC, float Scale, float RegenBonus)
{
    auto Spec = ASC.MakeOutgoingSpec(StaticClass(), 1.f, ASC.MakeEffectContext());
    Spec.Data->SetSetByCallerMagnitude(TAG_ArmorScale, FMath::Clamp(Scale, 0.f, 1.f));
    Spec.Data->SetSetByCallerMagnitude(TAG_GearRegen, RegenBonus);
    return ASC.ApplyGameplayEffectSpecToSelf(*Spec.Data);
}
