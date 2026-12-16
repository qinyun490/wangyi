// 系统：物品·战斗 / 职责：使用道具的 GameplayAbility（扣资源、施加效果） / 信号：无 / 方法：见 URuinsUseItemAbility / 依赖：UGameplayAbility
#pragma once
#include "Abilities/GameplayAbility.h"
#include "RuinsUseItemAbility.generated.h"

UCLASS(meta=(DisplayName="使用背包物品"))
class WANGYI_API URuinsUseItemAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    URuinsUseItemAbility();
protected:
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
private:
    UFUNCTION() void FinishUse();
    FName ItemID;
    int32 StackUID = INDEX_NONE;
};

UCLASS(meta=(DisplayName="遗迹装备主动技能"))
class WANGYI_API URuinsPowerAbility:public UGameplayAbility
{
 GENERATED_BODY()
public:
 URuinsPowerAbility();
 virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation,const FGameplayEventData* Event)override;
};

