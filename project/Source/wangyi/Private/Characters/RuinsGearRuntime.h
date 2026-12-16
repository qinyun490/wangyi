#pragma once
#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/RaidDesign.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"

// 自 main 并入的装备/攻击共享解释：装备定义、动作类型、弹药与攻击碰撞通道。
namespace RuinsGear
{
inline const URaidGear* GearFor(const UInventoryComponent* Bag, FName ID)
{
    if (ID.IsNone()) return nullptr;
    const FItemDefinition* Def = Bag ? Bag->GetDefinition(ID) : nullptr;
    if (!Def || Def->Gear.IsNull())
        if (auto* Table = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous())
            Def = Table->FindRow<FItemDefinition>(ID, TEXT("装备表现"), false);
    return Def ? Def->Gear.LoadSynchronous() : nullptr;
}

inline ERaidStrike StrikeFor(FName ID, const URaidGear* Gear)
{
    if (Gear && Gear->Strike != ERaidStrike::Default) return Gear->Strike;
    if (ID == "ScoutBow") return ERaidStrike::Bow;
    if (ID == "SunMaul") return ERaidStrike::Hammer;
    if (ID == "LanternCaster" || (Gear && Gear->Power == EGearPower::Beam)) return ERaidStrike::Caster;
    return ERaidStrike::Blade;
}

inline FName AmmoFor(ERaidStrike Style, const URaidGear* Gear)
{
    if (Gear && !Gear->Ammo.IsNone()) return Gear->Ammo;
    return Style == ERaidStrike::Bow ? FName("StoneBolt") : FName("GlowRound");
}

// RaidAttack 在 DefaultEngine.ini 中注册。Pawn 默认忽略 Visibility，
// 单独走攻击通道，避免让其他玩家遮挡拾取、宝箱交互和地面查询。
inline ECollisionChannel RaidAttackChannel(const ARuinsMapCharacter& Attacker)
{
    const URaidDesign* Rules = Attacker.HasNetworkRaidStatus() ? URaidDesign::Get() : nullptr;
    return Rules && Rules->EnablePvP ? ECC_GameTraceChannel1 : ECC_Visibility;
}
}
