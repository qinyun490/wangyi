// 系统：关卡解密 / 职责：AExtractionChest 的固定奖励开启入口——不掷物品池，按奖励清单装入后沿用观察者/搜刮/转移流程 / 信号：无 / 方法：OpenWithReward / 依赖：AExtractionChest, UInventoryComponent, ASurvivalGameMode, ARuinsMapCharacter, FRuinsRewardStack
// 挂载场景：ARuinsCryptexChest::OpenVault 在密码正确后调用；内部奖励容器仍是 AExtractionChest

#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Game/SurvivalGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/World.h"

bool AExtractionChest::OpenWithReward(ACombatCharacter* Player, const TArray<FRuinsRewardStack>& Rewards, int32 Width, int32 Height)
{
    ASurvivalGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    ARuinsMapCharacter* Explorer = Cast<ARuinsMapCharacter>(Player);
    if (!HasAuthority() || !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player)
        || !IsValid(Explorer) || Player->Health <= 0.f || !Loot) return false;
    if (bLocked) return false;
    if (auto* Old = Explorer->SearchedChest.Get(); Old && Old != this) Explorer->CloseRaidContainerAuthority(Old);
    if (!bOpened)
    {
        if (auto* Bag = Player->FindComponentByClass<UInventoryComponent>()) Loot->ItemTable = Bag->ItemTable;
        if (!Loot->ItemTable) Loot->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        Loot->LoadContents({});
        Loot->GridWidth = FMath::Clamp(Width, 1, 8);
        Loot->GridHeight = FMath::Clamp(Height, 1, 9);
        int32 Requested = 0, Placed = 0;
        for (const FRuinsRewardStack& Stack : Rewards)
        {
            if (Stack.Item.IsNone() || Stack.Count <= 0) continue;
            Requested += Stack.Count;
            Placed += Loot->ReceiveLoot(Stack.Item, Stack.Count);
        }
        // 物品总量少于格子数；装不满要能在日志里看见，不能悄悄少东西。
        if (Placed < Requested)
            UE_LOG(LogTemp, Warning, TEXT("[Puzzle] 密码箱奖励未能全部装入：%d / %d 件（格子 %dx%d）"),
                Placed, Requested, Loot->GridWidth, Loot->GridHeight);
        UE_LOG(LogTemp, Display, TEXT("[Puzzle] 密码箱奖励装入：%d 件，容器 %dx%d"), Placed, Loot->GridWidth, Loot->GridHeight);
        bOpened = true;
        OnRep_Opened();
        SyncLoot();
        OnOpened();
    }
    if (!AddObserver(Explorer)) return false;
    Explorer->SearchedChest = this;
    Explorer->SetRaidInventoryOpenAuthority(true);
    NotifyObservers();
    return true;
}
