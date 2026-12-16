// 绯荤粺锛氳鑹?/ 鑱岃矗锛氱澧冨湴鍥炬帰绱㈣鑹茬殑鑳屽寘瀹瑰櫒鍚屾涓庤仈鏈轰氦浜?RPC锛堜粠 RuinsMapCharacter.cpp 鎸夎亴璐ｆ媶鍑猴紱鍗曟満娴佺▼涓嬭繖浜?RPC 涓嶈璋冪敤锛?/ 淇″彿锛氭棤 / 鏂规硶锛歋erverTransferItem, ResolveRaidContainer, ApplyRaidContainerSnapshot, CloseStorageLocal 绛?/ 渚濊禆锛欳haracters/RuinsMapCharacter.h
// 鎸傝浇鍦烘櫙锛氳 RuinsMapCharacter.h
#include "Characters/RuinsMapCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsEncumbrance.h"
#include "Abilities/RuinsItemEffects.h"
#include "Game/RuinsMapGameMode.h"
#include "Player/MatchPlayerState.h"
#include "Weapons/Weapon_Base.h"
#include "Engine/World.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Sight.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Math/RotationMatrix.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "EngineUtils.h"
#include "Quests/CampResident.h"
#include "Characters/ExplorerLocomotion.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Abilities/RuinsUseItemAbility.h"
#include "Gameplay/RuinsRitual.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Gameplay/RaidLoot.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMeshActor.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/RuinsTacticalMap.h"


void ARuinsMapCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidItems, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidInventoryVersion, COND_OwnerOnly);
    DOREPLIFETIME(ARuinsMapCharacter, VisibleWeapon);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidOutcome, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidPlayerCount, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidRequestSessionId, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidSeconds, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkExtraction, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, bNetworkExitAvailable, COND_OwnerOnly);
}

void ARuinsMapCharacter::SetNetworkRaidStatus(float Seconds, float Extraction, bool bExitAvailable, uint8 Outcome)
{
    if (!HasAuthority()) return;
    NetworkRaidSeconds = Seconds;
    NetworkExtraction = Extraction;
    bNetworkExitAvailable = bExitAvailable;
    NetworkRaidOutcome = Outcome;
    // 这里只更新对局状态；请求缓存/会话只在新对局或重连会话切换时重置。
}

void ARuinsMapCharacter::BeginRaidRequestSession(int32 SessionId)
{
    if (!HasAuthority()) return;
    RaidRequestSessionId = FMath::Max(1, SessionId);
    RequestCache.Reset();
    NextTransferRequestId = 1;
    NextDropRequestId = 1;
    LastTransferRequestId = 0;
    LastDropRequestId = 0;
    LastTransferResult = FRaidItemTransferResult();
    LastDropResult = FRaidDropResult();
    ForceNetUpdate();
}

void ARuinsMapCharacter::OnRep_RequestSession()
{
    // 新会话：客户端本地 RequestId 从头开始，旧会话已处理结果不能复用。
    RequestCache.Reset();
    NextTransferRequestId = 1;
    NextDropRequestId = 1;
    LastTransferRequestId = 0;
    LastDropRequestId = 0;
}

void ARuinsMapCharacter::ServerDropRaidItem_Implementation(FRaidDropRequest Request)
{
    auto FailDrop = [this, &Request](const FString& Reason)
    {
        FRaidDropResult Result;
        Result.RequestId = Request.RequestId;
        Result.bSuccess = false;
        Result.Reason = Reason;
        Result.SelfItems = InventoryComponent->Contents();
        Result.SelfVersion = RaidInventoryVersion;
        LastDropResult = Result;
        ClientRaidDropResult(Result);
    };
    if (!CanPerformAuthorityAction() || !bServerRaidInventoryOpen || (Locomotion && Locomotion->IsAttacking()))
    {
        FailDrop(TEXT("当前无法丢弃物品"));
        return;
    }
    if (Request.RequestId <= 0) return;
    if (Request.RequestId == LastDropRequestId)
    {
        ClientRaidDropResult(LastDropResult);
        return;
    }
    if (Request.RequestId < LastDropRequestId)
    {
        FailDrop(TEXT("请求已过期，请刷新背包"));
        return;
    }
    if (Request.From.Kind != ERaidContainerKind::Self || Request.FromVersion != RaidInventoryVersion)
    {
        FailDrop(TEXT("背包内容已变化，请刷新后重试"));
        return;
    }
    if (!DropAtFeet(InventoryComponent, Request.UID))
    {
        FailDrop(TEXT("无法丢弃：地面或物品状态不可用"));
        return;
    }
    FRaidDropResult Result;
    Result.RequestId = Request.RequestId;
    Result.bSuccess = true;
    Result.SelfItems = InventoryComponent->Contents();
    Result.SelfVersion = RaidInventoryVersion;
    LastDropRequestId = Request.RequestId;
    LastDropResult = Result;
    ClientRaidDropResult(Result);
}

void ARuinsMapCharacter::ClientRaidDropResult_Implementation(FRaidDropResult Result)
{
    if (Result.SelfVersion > 0) RaidInventoryVersion = Result.SelfVersion;
    ClientRaidInventoryVersion = Result.SelfVersion;
    InventoryComponent->LoadContents(Result.SelfItems);
    if (!Result.bSuccess && !Result.Reason.IsEmpty()) ShowNotice(Result.Reason);
}

void ARuinsMapCharacter::ServerCloseRaidContainer_Implementation(AExtractionChest* Chest)
{
    CloseRaidContainerAuthority(Chest);
}

void ARuinsMapCharacter::ServerSetRaidInventoryOpen_Implementation(bool bOpen)
{
    SetRaidInventoryOpenAuthority(bOpen);
}

void ARuinsMapCharacter::ClientCloseRaidContainer_Implementation(AExtractionChest* Chest)
{
    if (!Chest || SearchedChest.Get() == Chest) CloseStorageLocal(false);
}

void ARuinsMapCharacter::SetRaidInventoryOpenAuthority(bool bOpen)
{
    if (!HasAuthority()) return;
    bServerRaidInventoryOpen = bOpen;
    if (bOpen && UseAbility.IsValid())
    {
        auto* ASC = GetAbilitySystemComponent();
        const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(UseAbility) : nullptr;
        if (Spec && Spec->IsActive()) CancelItemUse();
    }
}

void ARuinsMapCharacter::CloseStorageLocal(bool bNotifyServer)
{
    // 单机流程没有服务器侧的容器占用需要回收：bNotifyServer 只为对齐 main 的调用点而保留。
    (void)bNotifyServer;
    CloseStorage();
}

void ARuinsMapCharacter::CloseRaidContainerAuthority(AExtractionChest* Chest)
{
    AExtractionChest* Target = IsValid(Chest) ? Chest : SearchedChest.Get();
    const bool bCurrent = !IsValid(Target) || SearchedChest.Get() == Target;
    if (IsValid(Target))
    {
        Target->RemoveObserver(this);
        if (SearchedChest.Get() == Target) SearchedChest.Reset();
    }
    // 旧容器被清理时如果玩家已经打开了新容器，不能把新容器的 UI/权限一起关掉。
    if (!bCurrent) return;
    bServerRaidInventoryOpen = false;
    if (IsLocallyControlled()) CloseStorageLocal(false);
    else ClientCloseRaidContainer(Target);
}

void ARuinsMapCharacter::OnRep_RaidItems()
{
    if (!InventoryComponent->ItemTable)
        InventoryComponent->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    InventoryComponent->LoadContents(RaidItems);
    ClientRaidInventoryVersion = RaidInventoryVersion;
}

void ARuinsMapCharacter::OnRep_RaidInventoryVersion()
{
    // 客户端在收到服务端版本后立即用新版本提交后续请求；无需重建 UI。
}

void ARuinsMapCharacter::ClientRaidInteractionNotice_Implementation(const FString& NoticeText)
{
    ShowNotice(NoticeText);
}

void ARuinsMapCharacter::NotifyRaidInteraction(const FString& Text)
{
    // 服务器上的提示必须走 Client RPC 才能显示在所属玩家屏幕上；监听服主机直接显示。
    if (HasAuthority()) ClientRaidInteractionNotice(Text);
    else ShowNotice(Text);
}

void ARuinsMapCharacter::ClientOpenRaidContainer_Implementation(AExtractionChest* Chest,
    const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version)
{
    ApplyRaidContainerSnapshot(Chest, Items, GridWidth, GridHeight, Version);
}

void ARuinsMapCharacter::ApplyRaidContainerSnapshot(AExtractionChest* Chest,
    const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version)
{
    if (!IsValid(Chest)) return;
    // 已经打开同一个容器时只刷新内容，避免每次拾取都关闭再打开界面。
    const bool bAlreadyOpen = StoragePanel.IsValid() && SearchedChest.Get() == Chest;
    if (!bAlreadyOpen)
    {
        CloseStorageLocal(false);
        SearchedChest = Chest;
    }
    if (Chest->Loot)
    {
        // 只用于表现层展示箱内物品；权威内容与拾取结果仍以服务器为准。
        if (!Chest->Loot->ItemTable)
            Chest->Loot->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        Chest->Loot->GridWidth = FMath::Max(1, GridWidth);
        Chest->Loot->GridHeight = FMath::Max(1, GridHeight);
        Chest->Loot->LoadContents(Items);
    }
    Chest->LootVersion = Version;
    Chest->SnapshotVersion = Version;
    if (!bAlreadyOpen) ToggleStorage();
}
