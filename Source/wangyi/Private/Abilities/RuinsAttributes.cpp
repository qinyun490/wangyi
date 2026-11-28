#include "Abilities/RuinsAttributes.h"
#include "Net/UnrealNetwork.h"

URuinsAttributes::URuinsAttributes()
    : Health(100.f), MaxHealth(100.f), Stamina(100.f), DamageScale(1.f), StaminaRegen(10.f) {}

void URuinsAttributes::Clamp(const FGameplayAttribute& A, float& Value) const
{
    if (A == GetHealthAttribute()) Value = FMath::Clamp(Value, 0.f, GetMaxHealth());
    else if (A == GetStaminaAttribute()) Value = FMath::Clamp(Value, 0.f, 100.f);
    else if (A == GetDamageScaleAttribute()) Value = FMath::Clamp(Value, 0.f, 1.f);
    else if (A == GetMaxHealthAttribute()) Value = FMath::Max(1.f, Value);
    else if (A == GetStaminaRegenAttribute()) Value = FMath::Max(0.f, Value);
}
void URuinsAttributes::PreAttributeBaseChange(const FGameplayAttribute& A, float& Value) const
{
    Super::PreAttributeBaseChange(A, Value);
    Clamp(A, Value);
}
void URuinsAttributes::PreAttributeChange(const FGameplayAttribute& A, float& Value)
{
    Super::PreAttributeChange(A, Value);
    Clamp(A, Value);
}
void URuinsAttributes::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION_NOTIFY(URuinsAttributes, Health, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(URuinsAttributes, MaxHealth, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(URuinsAttributes, Stamina, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(URuinsAttributes, DamageScale, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(URuinsAttributes, StaminaRegen, COND_None, REPNOTIFY_Always);
}

void URuinsAttributes::OnRep_Health(const FGameplayAttributeData& Old)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(URuinsAttributes, Health, Old);
}

void URuinsAttributes::OnRep_MaxHealth(const FGameplayAttributeData& Old)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(URuinsAttributes, MaxHealth, Old);
}

void URuinsAttributes::OnRep_Stamina(const FGameplayAttributeData& Old)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(URuinsAttributes, Stamina, Old);
}

void URuinsAttributes::OnRep_DamageScale(const FGameplayAttributeData& Old)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(URuinsAttributes, DamageScale, Old);
}

void URuinsAttributes::OnRep_StaminaRegen(const FGameplayAttributeData& Old)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(URuinsAttributes, StaminaRegen, Old);
}
