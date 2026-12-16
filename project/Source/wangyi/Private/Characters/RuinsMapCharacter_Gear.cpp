// 系统：角色 / 职责：遗迹角色的装备成长、充能与主动装备技能（自 main 并入），以及护甲效果与可使用堆叠判定 / 信号：无 / 方法：CanUseStack, RefreshArmorEffects, ApplyTraining, ChargeGear, GearSkill, ArmorSkill, ServerGearSkill, ExecuteGearSkill / 依赖：ARuinsMapCharacter, URaidDesign, ARuinsBossBeam, URuinsPowerAbility
#include "Characters/RuinsMapCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
#include "Abilities/RuinsUseItemAbility.h"
#include "Characters/CombatCharacter.h"
#include "Characters/ExplorerLocomotion.h"
#include "Characters/RuinsGearRuntime.h"
#include "EngineUtils.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Gameplay/RaidDesign.h"
#include "Inventory/InventoryComponent.h"
#include "Kismet/GameplayStatics.h"

bool ARuinsMapCharacter::CanUseStack(int32 UID, FInventoryItem& Stack) const
{
    if (!CanPerformAuthorityAction() || bServerRaidInventoryOpen || !InventoryComponent->FindItem(UID, Stack)
        || Stack.Container != EContainerType::Grid || Stack.StackCount < 1) return false;
    const auto* Def = InventoryComponent->GetDefinition(Stack.ItemID);
    if (!Def || (Def->UseSeconds > 0.f && GetVelocity().SizeSquared() > 100.f)) return false;
    if (Def->Recharge > 0)
    {
        for (auto& Slot : InventoryComponent->Slots)
            if (Slot.Item.Energy >= 0)
                if (auto* G = RuinsGear::GearFor(InventoryComponent, Slot.Item.ItemID);
                    G && Slot.Item.Energy < G->MaxEnergy) return true;
        return false;
    }
    return (Def->HealAmount > 0.f && Health < MaxHealth)
        || (Def->StaminaAmount > 0.f && GetVitals()->GetStamina() < GetVitals()->GetMaxStamina());
}

void ARuinsMapCharacter::RefreshArmorEffects()
{
    auto* ASC = GetAbilitySystemComponent();
    for (auto It = EquippedEffects.CreateIterator(); It; ++It)
    {
        const int32 Slot = It.Key();
        if (!InventoryComponent->Slots.IsValidIndex(Slot) || InventoryComponent->Slots[Slot].Item.ItemID != It.Value().ItemID)
        {
            ASC->RemoveActiveGameplayEffect(It.Value().Handle);
            It.RemoveCurrent();
        }
    }
    for (int32 Slot = 0; Slot < InventoryComponent->Slots.Num(); ++Slot)
    {
        const auto& Item = InventoryComponent->Slots[Slot].Item;
        if (Item.IsEmpty() || EquippedEffects.Contains(Slot)) continue;
        const auto* Def = InventoryComponent->GetDefinition(Item.ItemID);
        if (!Def || Def->Type != EItemType::Equipment) continue;
        if (Def->DamageTakenScale == 1.f && Def->StaminaRegenBonus == 0.f) continue;
        const auto Handle = URuinsArmorEffect::Equip(*ASC, Def->DamageTakenScale, Def->StaminaRegenBonus);
        if (Handle.IsValid()) EquippedEffects.Add(Slot, {Item.ItemID, Handle});
    }
}

void ARuinsMapCharacter::ApplyTraining(const TArray<FName>& Marks)
{
    if (!HasAuthority() || bTrained) return;
    bTrained = true;
    URaidDesign::Capacity(Marks, InventoryComponent, nullptr);
    auto Value = [&](FName Id, float Max) { return FMath::Clamp(URaidDesign::Bonus(Marks, Id), 0.f, Max); };
    SearchBonus = Value("Search", 100.f);
    HealBonus = Value("Heal", 100.f);
    CarryBonus = Value("Carry", 30.f);
    ChangeHealthCapacity(Value("Life", 30.f), Value("Life", 30.f));
    auto* ASC = GetAbilitySystemComponent();
    const float Cap = 100.f + Value("Stamina", 80.f);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetMaxStaminaAttribute(), Cap);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaAttribute(), Cap);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaRegenAttribute(), 10.f + Value("Regen", 10.f));
    InventoryComponent->OnInventoryChanged.Broadcast();
}

bool ARuinsMapCharacter::ChargeGear(int32 Amount)
{
    for (auto& Slot : InventoryComponent->Slots)
    {
        auto& I = Slot.Item;
        if (I.IsEmpty() || I.Energy < 0) continue;
        auto* D = InventoryComponent->GetDefinition(I.ItemID);
        auto* G = D ? D->Gear.LoadSynchronous() : nullptr;
        if (!G || I.Energy >= G->MaxEnergy) continue;
        if (Amount > 0)
        {
            I.Energy = FMath::Min<int64>(G->MaxEnergy, int64(I.Energy) + Amount);
            RefreshHandWeapon();
        }
        return true;
    }
    return false;
}

void ARuinsMapCharacter::GearSkill() { if (CanControl() && !bInventoryOpen) ServerGearSkill(false); }
void ARuinsMapCharacter::ArmorSkill() { if (CanControl() && !bInventoryOpen) ServerGearSkill(true); }

URuinsPowerAbility::URuinsPowerAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerExecution;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void URuinsPowerAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    auto* Player = Cast<ARuinsMapCharacter>(Info->AvatarActor.Get());
    const bool Ok = Player && Player->ExecuteGearSkill(GetAbilityLevel() == 2);
    EndAbility(Handle, Info, Activation, true, !Ok);
}

void ARuinsMapCharacter::ServerGearSkill_Implementation(bool Armor)
{
    if (!CanResolveAttack() || bServerRaidInventoryOpen || Locomotion->IsAttacking() || !CanPerformAuthorityAction()) return;
    FGameplayAbilitySpec Spec(URuinsPowerAbility::StaticClass(), Armor ? 2 : 1);
    GetAbilitySystemComponent()->GiveAbilityAndActivateOnce(Spec);
}

bool ARuinsMapCharacter::ExecuteGearSkill(bool Armor)
{
    if (!CanResolveAttack()) return false;
    float& Ready = Armor ? ArmorReady : GearReady;
    const float Now = GetWorld()->GetTimeSeconds();
    if (Now < Ready)
    {
        NotifyRaidInteraction(TEXT("装备冷却中"));
        return false;
    }
    for (auto& Slot : InventoryComponent->Slots)
    {
        auto& I = Slot.Item;
        if (I.IsEmpty() || (Armor ? Slot.SlotName != "Armor" : I.ItemID != EquippedAttackItem())) continue;
        const auto* Def = InventoryComponent->GetDefinition(I.ItemID);
        auto* G = Def ? Def->Gear.LoadSynchronous() : nullptr;
        if (!G || G->MaxEnergy <= 0 || G->Cost <= 0 || G->Magnitude < 0 || G->Range <= 0) break;
        const int32 Energy = I.Energy < 0 ? G->MaxEnergy : FMath::Min(I.Energy, G->MaxEnergy);
        const int32 Life = I.Durability < 0 ? G->Life : I.Durability;
        if (Energy < G->Cost || Life <= 0)
        {
            NotifyRaidInteraction(TEXT("能量或耐久不足，请充能或维护"));
            return false;
        }
        auto* Custom = G->Ability.LoadSynchronous();
        if (!G->Ability.IsNull() && (!Custom || !GetAbilitySystemComponent()))
        {
            NotifyRaidInteraction(TEXT("装备技能不可用"));
            return false;
        }
        if (!Custom && G->Power == EGearPower::Restore && Health >= MaxHealth) return false;
        CancelItemUse();
        const float PreviousReady = Ready;
        Ready = Now + FMath::Max(1.f, G->Cooldown);
        if (!I.InstanceId.IsValid()) I.InstanceId = FGuid::NewGuid();
        const FGuid UsedId = I.InstanceId;
        const int32 OldEnergy = I.Energy, OldLife = I.Durability;
        I.Energy = Energy - G->Cost;
        I.Durability = Life - 1;
        if (Custom)
        {
            FGameplayAbilitySpec Spec(Custom);
            if (!GetAbilitySystemComponent()->GiveAbilityAndActivateOnce(Spec).IsValid())
            {
                Ready = PreviousReady;
                for (auto& Current : InventoryComponent->Slots)
                {
                    if (Current.Item.InstanceId != UsedId) continue;
                    Current.Item.Energy = OldEnergy;
                    Current.Item.Durability = OldLife;
                    break;
                }
                RefreshHandWeapon();
                NotifyRaidInteraction(TEXT("装备技能未能发动"));
                return false;
            }
        }
        NotifyRaidInteraction(FString::Printf(TEXT("能量 %d/%d · 耐久 %d"), Energy - G->Cost, G->MaxEnergy, Life - 1));
        RefreshHandWeapon();
        if (auto* Sound = G->Sound.LoadSynchronous()) UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
        if (Custom) return true;
        TGuardValue<bool> Power(bPowerHit, true);
        FVector Eye;
        FRotator Aim;
        GetActorEyesViewPoint(Eye, Aim);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(GearSkill), false, this);
        if (G->Power == EGearPower::Restore)
            URuinsResourceEffect::Apply(*GetAbilitySystemComponent(), G->Magnitude, 0.f);
        else if (G->Power == EGearPower::Beam)
        {
            FHitResult Hit;
            const FVector End = Eye + Aim.Vector() * G->Range;
            GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, RuinsGear::RaidAttackChannel(*this), Params);
            const FVector Delta = (Hit.bBlockingHit ? Hit.ImpactPoint : End) - Eye;
            FActorSpawnParameters Spawn;
            Spawn.Owner = this;
            if (auto* Beam = GetWorld()->SpawnActor<ARuinsBossBeam>(Eye, Aim, Spawn))
            {
                Beam->Aim(Delta.GetSafeNormal(), Delta.Size(), 7.f, G->Tint);
                Beam->Pulse(.35f);
                Beam->UpdateBeam(nullptr, 0.f, 0.f);
                Beam->SetLifeSpan(.4f);
            }
            ApplyWeaponDamage(Hit.GetActor(), G->Magnitude);
        }
        else
        {
            for (TActorIterator<ACombatCharacter> It(GetWorld()); It; ++It)
            {
                if (*It == this || GetDistanceTo(*It) > G->Range) continue;
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, It->GetActorLocation(), ECC_Visibility, Params)
                    || Hit.GetActor() == *It)
                    ApplyWeaponDamage(*It, G->Magnitude);
            }
        }
        return true;
    }
    NotifyRaidInteraction(TEXT("未装备对应主动技能"));
    return false;
}
