// 系统：战斗 / 职责：GAS 属性集（生命与生命上限等），供药品与装备防护修改 / 信号：无 / 方法：见 URuinsAttributes 声明 / 依赖：UAttributeSet
#pragma once
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "RuinsAttributes.generated.h"

UCLASS(meta=(DisplayName="遗迹战斗属性"))
class WANGYI_API URuinsAttributes : public UAttributeSet
{
    GENERATED_BODY()
public:
    URuinsAttributes();
    virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& Value) override;
    virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& Value) const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Health, Category="属性", meta=(DisplayName="生命"))
    FGameplayAttributeData Health;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, Health)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Health)
    UFUNCTION() void OnRep_Health(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxHealth, Category="属性", meta=(DisplayName="生命上限"))
    FGameplayAttributeData MaxHealth;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, MaxHealth)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxHealth)
    UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MaxStamina, Category="属性", meta=(DisplayName="体力上限"))
    FGameplayAttributeData MaxStamina;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, MaxStamina)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MaxStamina)
    UFUNCTION() void OnRep_MaxStamina(const FGameplayAttributeData& Old);
    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Stamina, Category="属性", meta=(DisplayName="体力"))
    FGameplayAttributeData Stamina;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, Stamina)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(Stamina)
    UFUNCTION() void OnRep_Stamina(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_DamageScale, Category="属性", meta=(DisplayName="承伤倍率"))
    FGameplayAttributeData DamageScale;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, DamageScale)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(DamageScale)
    UFUNCTION() void OnRep_DamageScale(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_StaminaRegen, Category="属性", meta=(DisplayName="每秒体力恢复"))
    FGameplayAttributeData StaminaRegen;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, StaminaRegen)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(StaminaRegen)
    UFUNCTION() void OnRep_StaminaRegen(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_CarriedWeight, Category="属性", meta=(DisplayName="当前负重（kg）"))
    FGameplayAttributeData CarriedWeight;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, CarriedWeight)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(CarriedWeight)
    UFUNCTION() void OnRep_CarriedWeight(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_MoveSpeedMultiplier, Category="属性", meta=(DisplayName="移动速度倍率"))
    FGameplayAttributeData MoveSpeedMultiplier;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, MoveSpeedMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(MoveSpeedMultiplier)
    UFUNCTION() void OnRep_MoveSpeedMultiplier(const FGameplayAttributeData& Old);

    UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_StaminaDrainMultiplier, Category="属性", meta=(DisplayName="体力消耗倍率"))
    FGameplayAttributeData StaminaDrainMultiplier;
    GAMEPLAYATTRIBUTE_PROPERTY_GETTER(URuinsAttributes, StaminaDrainMultiplier)
    GAMEPLAYATTRIBUTE_VALUE_GETTER(StaminaDrainMultiplier)
    UFUNCTION() void OnRep_StaminaDrainMultiplier(const FGameplayAttributeData& Old);
private:
    void Clamp(const FGameplayAttribute& Attribute, float& Value) const;
};