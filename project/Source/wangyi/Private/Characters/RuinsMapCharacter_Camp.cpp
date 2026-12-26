// 系统：营地 / 职责：探索角色的营地/仓库模块——打开与关闭格子仓库面板，以及仓库/背包之间的格子存取 / 信号：无 / 方法：ToggleStorage, CloseStorage, CanUseLoot, PickupGround, DropAtFeet / 依赖：ARuinsMapCharacter, FStorageView, URuinsQuests, UInventoryComponent, ARaidGroundLoot
// 挂载场景：随 ARuinsMapCharacter 一起编译；本文件是它的一个模块（宿主文件名 + 下划线 + 模块名，通用规范 §3.2）
//
// 为什么单独一个文件（§4.10）：宿主 Characters/RuinsMapCharacter.cpp 超过 400 行上限。
// 这里整块是 2026-11-24 从 main 并入的营地/仓库那条线（Tab 开面板 → 格子拖拽 → 落地/拾取），
// 与移动/瞄准/开火那条战斗线互不依赖，拆开之后两边可以各自改。

#include "Characters/RuinsMapCharacter.h"

#include "Quests/RuinsQuests.h"
#include "UI/RuinsStorageView.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "EngineUtils.h"

// 名字统一用 main 的 ToggleStorage（头文件声明与 Tab 绑定都是它；develop 的 MapInventory 就是同一个函数，已合并）
void ARuinsMapCharacter::ToggleStorage()

{
    // 2026-11-24 合并后改了两点（原因见下）：
    //   ① 用逻辑状态 bInventoryOpen 判断开关，而不是面板指针 StoragePanel；
    //   ② 先落逻辑状态与输入抑制，再尝试建面板。
    // 原写法是 `if(!CanControl() || !PC || !View) return;` 挡在最前面、且用 StoragePanel 判开关。
    // 问题：面板是"表现"，需要 viewport；自动化/无头世界没有 viewport，于是整条路直接早退，
    // bInventoryOpen 永远为 false —— 而移动抑制、开火抑制、瞄准守卫（AMyCharacter::CanAim）
    // 依赖的都是这个逻辑状态，不是那个面板。真机 PIE 有 viewport 所以看不出来，
    // 但"逻辑状态依赖 UI 能不能建"本身就是错的耦合。
    if(bInventoryOpen){CloseStorage();return;}
    // 密码输入面板与仓库都是全屏面板：先关密码面板再开仓库会丢输入状态，直接拒绝切换。
    if(IsPasswordPanelOpen())return;
    // 自 main 并入①：大地图开着的时候不叠一层仓库面板（两个都是全屏 + UIOnly 输入，
    // 同时开会互相抢焦点，关掉其中一个就回不到游戏）。
    if(IsTacticalMapOpen()) return;
    if(!CanControl()) return;
    // 自 main 并入②：开面板顺手取消正在进行的用药读条。
    // 不取消的话，玩家开背包期间那条读条还在跑（移动抑制只在面板关闭后才由
    // CloseStorage 解开），会和面板的 UIOnly 输入打架。
    CancelItemUse();
    auto* PC=Cast<APlayerController>(GetController());
    bInventoryOpen=true;
    FireReleased();StopSprint();StopJumping();ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    OnInventoryOpened();
    if(!PC) return;
    StorageController=PC;
    // 自 main 并入③：面板是全屏的，开着的时候把手持物与本角色从渲染里藏掉，
    // 免得叠一层挡在前面的手臂/武器。关闭时按 HiddenForStorage 原样恢复
    // （只加不删：原本就在 PC->HiddenActors 里的条目不会被我们移除）。
    TArray<AActor*> CarriedActors;
    GetAttachedActors(CarriedActors,true,true);
    CarriedActors.Add(this);
    for(AActor* Actor:CarriedActors)
    {
        if(IsValid(Actor) && !PC->HiddenActors.Contains(Actor))
        {
            PC->HiddenActors.Add(Actor);
            HiddenForStorage.Add(Actor);
        }
    }
    if(MinimapPanel) MinimapPanel->SetVisibility(EVisibility::Collapsed);
    PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);
    // 面板本身仍然必须有 viewport 才能挂；没有就只保留上面那套逻辑状态与输入抑制
    auto* View=GetWorld()->GetGameViewport();
    if(!View || !GetGameInstance()) return;
    FStorageView Builder;
    StoragePanel=Builder.Make(GetGameInstance()->GetSubsystem<URuinsQuests>(),InventoryComponent,FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseStorage));
    View->AddViewportWidgetContent(StoragePanel.ToSharedRef(),80);
    FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;
}
void ARuinsMapCharacter::CloseStorage()
{
    // 同上：以逻辑状态为准。没有面板时也要能把状态关掉，
    // 否则（无 viewport 的环境）会卡在"背包开着、却没有任何面板可点关闭"。
    if(!bInventoryOpen && !StoragePanel)return;
    if(StoragePanel)
    {
        if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(StoragePanel.ToSharedRef());
    }
    SearchedChest.Reset();StoragePanel.Reset();bInventoryOpen=false;
    // 自 main 并入：面板关掉时把小地图与"为面板藏起来的演员"恢复回去
    // （顺序与 main 一致：先恢复小地图，再解输入抑制，最后清列表）。
    if(MinimapPanel) MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    if(auto* PC=StorageController.Get())
    {
        for(const auto& Actor:HiddenForStorage)
            if(Actor.IsValid())PC->HiddenActors.Remove(Actor.Get());
        PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;
    }
    HiddenForStorage.Reset();StorageController.Reset();OnInventoryClosed();
}

bool ARuinsMapCharacter::CanUseLoot(UInventoryComponent* Container)const
{
    if(!Container || !bInventoryOpen)return false;
    if(auto* Chest=SearchedChest.Get())return Chest->Loot==Container && Chest->CanSearch(this);
    auto* Ground=Cast<ARaidGroundLoot>(Container->GetOwner());
    return Ground && Ground->Items==Container && Ground->Reachable(this);
}
void ARuinsMapCharacter::PickupGround(ARaidGroundLoot* Ground)
{
    if(!Ground || !Ground->Reachable(this))return;
    auto Contents=Ground->Items->GetGridItems();
    if(Contents.IsEmpty())return;
    auto& Stack=Contents[0];
    const auto* Def=InventoryComponent->GetDefinition(Stack.ItemID);
    int32 Count=Def && !Def->Gear.IsNull()
        ? (InventoryComponent->AutoTransfer(Ground->Items,Stack.UID)?Stack.StackCount:0)
        : InventoryComponent->ReceiveLoot(Stack.ItemID,Stack.StackCount);
    if(!Count){ShowNotice(TEXT("背包空间不足 · Tab 整理"));return;}
    Stack.StackCount-=Count;if(!Stack.StackCount)Contents.Reset();
    Ground->Items->LoadContents(Contents);Ground->Sync();
    ShowNotice(FString::Printf(TEXT("已拾取 ×%d"),Count));
}
bool ARuinsMapCharacter::DropAtFeet(UInventoryComponent* From,int32 UID)
{
    auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
    FInventoryItem I;
    if(!bInventoryOpen || (From!=InventoryComponent && From!=Q->Safe) || !From->FindItem(UID,I))return false;
    if(auto* D=From->GetDefinition(I.ItemID); D && !D->AllowDrop)return false;
    FHitResult Floor;
    if(!GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,230),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DropFloor),false,this)))return false;
    FTransform T(Floor.ImpactPoint+FVector(0,0,14));
    auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
    if(!Ground)return false;
    Ground->PointID=FGuid::NewGuid().ToString();
    Ground->Items->ItemTable=InventoryComponent->ItemTable;
    Ground->Items->GridWidth=Ground->Items->GridHeight=FMath::Max(InventoryComponent->GridWidth,InventoryComponent->GridHeight);
    Ground->AppearanceChance=0;
    auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(Ground->PointID);
    I.GridX=I.GridY=0;I.Container=EContainerType::Grid;I.SlotIndex=INDEX_NONE;
    Record.Items={I};Record.Searched=true;
    Ground->FinishSpawning(T);
    const auto Before=From->Contents();From->DropItem(UID);
    if(From==Q->Safe && !Q->SaveStorage()){
        From->LoadContents(Before);Ground->Items->LoadContents({});Ground->Sync();return false;
    }
    return true;
}
