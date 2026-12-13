#include "Abilities/RuinsUseItemAbility.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
#include "Characters/RuinsMapCharacter.h"
#include "Inventory/InventoryComponent.h"

URuinsUseItemAbility::URuinsUseItemAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void URuinsUseItemAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    auto* Player = Cast<ARuinsMapCharacter>(Info->AvatarActor.Get());
    FInventoryItem Stack;
    if (!Player || !Player->CanUseStack(Player->RequestedStackUID, Stack))
    {
        if (Player) Player->NotifyRaidInteraction(TEXT("当前无法使用该物品"));
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }
    ItemID = Stack.ItemID;
    StackUID = Stack.UID;
    const float Seconds = Player->InventoryComponent->GetDefinition(ItemID)->UseSeconds/(1.f+FMath::Clamp(Player->HealBonus,0.f,100.f)*.01f);
    if (Seconds <= 0.f)
    {
        FinishUse();
        return;
    }
    Player->NotifyRaidInteraction(FString::Printf(TEXT("正在使用%s（%.1f秒），移动会中断"),
        *Player->InventoryComponent->GetDefinition(ItemID)->DisplayName.ToString(), Seconds));
    auto* Delay = UAbilityTask_WaitDelay::WaitDelay(this, Seconds);
    Delay->OnFinish.AddDynamic(this, &URuinsUseItemAbility::FinishUse);
    Delay->ReadyForActivation();
}

void URuinsUseItemAbility::FinishUse()
{
    auto* Player = Cast<ARuinsMapCharacter>(GetAvatarActorFromActorInfo());
    FInventoryItem Stack;
    bool bApplied = false;
    if (Player && Player->CanUseStack(StackUID, Stack) && Stack.ItemID == ItemID)
    {
        // Copy magnitudes before the inventory change delegate can refresh the UI.
        const auto* Def = Player->InventoryComponent->GetDefinition(ItemID);
        const float Heal = Def->HealAmount;
        const float Stamina = Def->StaminaAmount;
        if (Player->InventoryComponent->ConsumeOne(ItemID, StackUID))
        {
            if(Def->Recharge>0)Player->ChargeGear(Def->Recharge);
            URuinsResourceEffect::Apply(*Player->GetAbilitySystemComponent(), Heal, Stamina);
            Player->NotifyRaidInteraction(TEXT("物品使用成功"));
            bApplied = true;
        }
    }
    if (!bApplied && Player) Player->NotifyRaidInteraction(TEXT("使用已中断，未消耗物品"));
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
}
