// 绯荤粺锛氳鑹?/ 鑱岃矗锛氳儗鍖呭鍣ㄤ箣闂寸殑鎼繍鍒ゅ畾涓庣粨绠楋紙鏍煎瓙鈫旀Ы浣嶃€佸爢鍙犳孩鍑恒€佽法瀹瑰櫒杞Щ鐨?RPC 鍏ュ彛锛?/ 淇″彿锛氭棤 / 鏂规硶锛歋erverTransferItem, ResolveRaidContainer, RequestRaidTransfer, BuildTransferResult 绛?/ 渚濊禆锛欳haracters/RuinsMapCharacter.h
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

bool ARuinsMapCharacter::CanPerformAuthorityAction() const
{
    // 专服上的远程 Pawn 不是 IsLocallyControlled，不能用本地输入/UI 条件判断服务器行为。
    if (!HasAuthority() || !GetController() || Health <= 0.f) return false;
    if (HasNetworkRaidStatus()) return NetworkRaidOutcome == uint8(EExtractionResult::Playing);
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || (GetNetMode() == NM_Standalone && Mode->Result == EExtractionResult::Waiting);
}

void ARuinsMapCharacter::ServerMoveRaidItem_Implementation(int32 UID, bool bRotated, FIntPoint Cell, int32 Slot)
{
    if (!HasNetworkRaidStatus() || !CanResolveAttack() || Locomotion->IsAttacking()) return;
    if (Slot < INDEX_NONE || Slot >= InventoryComponent->GetSlots().Num() ||
        (Slot == INDEX_NONE && (Cell.X < 0 || Cell.Y < 0 || Cell.X >= InventoryComponent->GridWidth ||
          Cell.Y >= InventoryComponent->GridHeight))) return;
    if (!InventoryComponent->MoveDraggedItem(InventoryComponent, UID, bRotated, Cell, Slot))
        ClientRaidInteractionNotice(TEXT("物品位置已变化或目标空间不足"));
}

FRaidContainerRef ARuinsMapCharacter::MakeRaidContainerRef(UInventoryComponent* Container) const
{
    FRaidContainerRef Ref;
    if (!Container) return Ref;
    if (Container == InventoryComponent) { Ref.Kind = ERaidContainerKind::Self; return Ref; }
    if (auto* Chest = Cast<AExtractionChest>(Container->GetOwner());
        Chest && Chest->Loot == Container && SearchedChest.Get() == Chest)
    {
        Ref.Kind = ERaidContainerKind::Chest;
        Ref.Id = FName(*Chest->PointID);
        return Ref;
    }
    if (auto* Ground = Cast<ARaidGroundLoot>(Container->GetOwner());
        Ground && Ground->Items == Container && Ground->Reachable(this))
    {
        Ref.Kind = ERaidContainerKind::Ground;
        Ref.Id = FName(*Ground->PointID);
        return Ref;
    }
    return Ref;
}

void ARuinsMapCharacter::RequestRaidTransfer(const FRaidContainerRef& From, const FRaidContainerRef& To,
    int32 UID, bool bRotated, FIntPoint Cell, int32 Slot)
{
    if (!HasNetworkRaidStatus() || !From.IsValid() || !To.IsValid()) return;
    FRaidItemTransferRequest Request;
    Request.RequestId = NextTransferRequestId++;
    Request.From = From;
    Request.To = To;
    Request.UID = UID;
    Request.bRotated = bRotated;
    Request.Cell = Cell;
    Request.Slot = Slot;
    auto VersionOf = [this](const FRaidContainerRef& Ref) -> int32
    {
        if (Ref.Kind == ERaidContainerKind::Self)
            return HasAuthority() ? RaidInventoryVersion : ClientRaidInventoryVersion;
        if (Ref.Kind == ERaidContainerKind::Chest)
        {
            auto* Chest = SearchedChest.Get();
            return Chest && FName(*Chest->PointID) == Ref.Id
                ? (HasAuthority() ? Chest->LootVersion : Chest->SnapshotVersion) : 0;
        }
        if (Ref.Kind == ERaidContainerKind::Ground)
            for (TActorIterator<ARaidGroundLoot> It(GetWorld()); It; ++It)
                if (FName(*It->PointID) == Ref.Id) return HasAuthority() ? It->LootVersion : It->SnapshotVersion;
        return 0;
    };
    Request.FromVersion = VersionOf(From);
    Request.ToVersion = VersionOf(To);
    if (HasAuthority()) ServerTransferItem_Implementation(Request);
    else ServerTransferItem(Request);
}

void ARuinsMapCharacter::RequestRaidDrop(const FRaidContainerRef& From, int32 UID)
{
    if (!HasNetworkRaidStatus() || From.Kind != ERaidContainerKind::Self) return;
    FRaidDropRequest Request;
    Request.RequestId = NextDropRequestId++;
    Request.From = From;
    Request.UID = UID;
    Request.FromVersion = HasAuthority() ? RaidInventoryVersion : ClientRaidInventoryVersion;
    if (HasAuthority()) ServerDropRaidItem_Implementation(Request);
    else ServerDropRaidItem(Request);
}

bool ARuinsMapCharacter::ResolveRaidContainer(const FRaidContainerRef& Ref, UInventoryComponent*& OutInventory,
    int32& OutVersion, AExtractionChest*& OutChest, ARaidGroundLoot*& OutGround, FString& OutError) const
{
    OutInventory = nullptr;
    OutChest = nullptr;
    OutGround = nullptr;
    OutVersion = 0;
    if (Ref.Kind == ERaidContainerKind::Self)
    {
        OutInventory = InventoryComponent;
        OutVersion = RaidInventoryVersion;
        return true;
    }
    if (Ref.Kind == ERaidContainerKind::Chest)
    {
        auto* Chest = SearchedChest.Get();
        if (!Chest || !Chest->CanSearch(this) || !Chest->IsObserver(this) || FName(*Chest->PointID) != Ref.Id)
        {
            OutError = TEXT("容器访问已失效");
            return false;
        }
        OutChest = Chest;
        OutInventory = Chest->Loot;
        OutVersion = Chest->LootVersion;
        return true;
    }
    if (Ref.Kind == ERaidContainerKind::Ground)
    {
        for (TActorIterator<ARaidGroundLoot> It(GetWorld()); It; ++It)
        {
            if (FName(*It->PointID) != Ref.Id || !It->Reachable(this)) continue;
            OutGround = *It;
            OutInventory = It->Items;
            OutVersion = It->LootVersion;
            return true;
        }
        OutError = TEXT("地面物品已失效");
        return false;
    }
    OutError = TEXT("非法容器");
    return false;
}

FRaidItemTransferResult ARuinsMapCharacter::BuildTransferResult(const FRaidItemTransferRequest& Request,
    bool bSuccess, const FString& Reason, UInventoryComponent* FromInventory, UInventoryComponent* ToInventory,
    int32 FromVersion, int32 ToVersion, AExtractionChest* Chest, ARaidGroundLoot* Ground) const
{
    FRaidItemTransferResult Result;
    Result.RequestId = Request.RequestId;
    Result.bSuccess = bSuccess;
    Result.Reason = Reason;
    Result.From = Request.From;
    Result.To = Request.To;
    Result.FromVersion = FromVersion;
    Result.ToVersion = ToVersion;
    Result.SelfVersion = RaidInventoryVersion;
    Result.SelfItems = InventoryComponent ? InventoryComponent->Contents() : TArray<FInventoryItem>();
    if (FromInventory) Result.FromItems = FromInventory->GetGridItems();
    if (ToInventory) Result.ToItems = ToInventory->GetGridItems();
    Result.Chest = IsValid(Chest) ? Chest : nullptr;
    Result.Ground = IsValid(Ground) ? Ground : nullptr;
    if (Request.From.Kind == ERaidContainerKind::Self) Result.FromVersion = RaidInventoryVersion;
    else if (Request.From.Kind == ERaidContainerKind::Chest && Result.Chest) Result.FromVersion = Result.Chest->LootVersion;
    else if (Request.From.Kind == ERaidContainerKind::Ground && Result.Ground) Result.FromVersion = Result.Ground->LootVersion;
    if (Request.To.Kind == ERaidContainerKind::Self) Result.ToVersion = RaidInventoryVersion;
    else if (Request.To.Kind == ERaidContainerKind::Chest && Result.Chest) Result.ToVersion = Result.Chest->LootVersion;
    else if (Request.To.Kind == ERaidContainerKind::Ground && Result.Ground) Result.ToVersion = Result.Ground->LootVersion;
    return Result;
}

void ARuinsMapCharacter::SendTransferResult(const FRaidItemTransferResult& Result)
{
    LastTransferResult = Result;
    ClientRaidTransferResult(Result);
}

void ARuinsMapCharacter::ServerTransferItem_Implementation(FRaidItemTransferRequest Request)
{
    auto Fail = [this, &Request](const FString& Reason)
    {
        UInventoryComponent* FromInventory = nullptr;
        UInventoryComponent* ToInventory = nullptr;
        AExtractionChest* FromChest = nullptr;
        AExtractionChest* ToChest = nullptr;
        ARaidGroundLoot* FromGround = nullptr;
        ARaidGroundLoot* ToGround = nullptr;
        int32 FromVersion = 0, ToVersion = 0;
        FString Ignored;
        ResolveRaidContainer(Request.From, FromInventory, FromVersion, FromChest, FromGround, Ignored);
        ResolveRaidContainer(Request.To, ToInventory, ToVersion, ToChest, ToGround, Ignored);
        const FRaidItemTransferResult Result = BuildTransferResult(Request, false, Reason,
            FromInventory, ToInventory, FromVersion, ToVersion,
            FromChest ? FromChest : ToChest, FromGround ? FromGround : ToGround);
        SendTransferResult(Result);
    };

    if (!CanPerformAuthorityAction() || !bServerRaidInventoryOpen || (Locomotion && Locomotion->IsAttacking()))
    {
        Fail(TEXT("当前无法操作背包"));
        return;
    }
    if (Request.RequestId <= 0) return;
    if (Request.RequestId == LastTransferRequestId)
    {
        ClientRaidTransferResult(LastTransferResult);
        return;
    }
    if (Request.RequestId < LastTransferRequestId)
    {
        Fail(TEXT("请求已过期，请刷新容器"));
        return;
    }

    UInventoryComponent* Source = nullptr;
    UInventoryComponent* Target = nullptr;
    AExtractionChest* SourceChest = nullptr;
    AExtractionChest* TargetChest = nullptr;
    ARaidGroundLoot* SourceGround = nullptr;
    ARaidGroundLoot* TargetGround = nullptr;
    int32 SourceVersion = 0, TargetVersion = 0;
    FString Error;
    if (!ResolveRaidContainer(Request.From, Source, SourceVersion, SourceChest, SourceGround, Error) ||
        !ResolveRaidContainer(Request.To, Target, TargetVersion, TargetChest, TargetGround, Error))
    {
        Fail(Error.IsEmpty() ? TEXT("容器不可用") : Error);
        return;
    }
    if (Request.To.Kind == ERaidContainerKind::Ground)
    {
        Fail(TEXT("不能直接把物品放进地面"));
        return;
    }
    if (Request.From.Kind != ERaidContainerKind::Self && Request.To.Kind != ERaidContainerKind::Self)
    {
        Fail(TEXT("必须有一端是自身背包"));
        return;
    }
    if (Request.From.Kind == Request.To.Kind && Request.From.Id == Request.To.Id && !Request.From.IsSelf())
    {
        Fail(TEXT("不能在同一容器内转移"));
        return;
    }
    if (Request.FromVersion != SourceVersion || Request.ToVersion != TargetVersion)
    {
        Fail(TEXT("容器内容已变化，请刷新后重试"));
        return;
    }
    FInventoryItem Item;
    if (!Source || !Target || !Source->FindItem(Request.UID, Item))
    {
        Fail(TEXT("物品已被移走"));
        return;
    }
    if (Request.Slot < INDEX_NONE || Request.Slot >= Target->GetSlots().Num()
        || (Request.Slot == INDEX_NONE && (Request.Cell.X < 0 || Request.Cell.Y < 0
            || Request.Cell.X >= Target->GridWidth || Request.Cell.Y >= Target->GridHeight)))
    {
        Fail(TEXT("目标位置无效"));
        return;
    }

    bool bMoved = false;
    if (Source == Target)
    {
        if (Request.Slot != INDEX_NONE && Target->Slots.IsValidIndex(Request.Slot)
            && !Target->Slots[Request.Slot].Item.IsEmpty())
            bMoved = Target->PlaceItemInSlot(Request.UID, Request.Slot);
        else
            bMoved = Source->MoveDraggedItem(Source, Request.UID,
                Request.bRotated, Request.Cell, Request.Slot);
    }
    else if (Target == InventoryComponent && Request.Slot != INDEX_NONE
        && Target->Slots.IsValidIndex(Request.Slot) && !Target->Slots[Request.Slot].Item.IsEmpty())
    {
        bMoved = Target->TransferWithSlotSwap(Source, Request.UID, Request.bRotated, Request.Slot);
    }
    else if (Target->CanTransfer(Source, Request.UID, Request.bRotated, Request.Cell, Request.Slot))
    {
        bMoved = Target->Transfer(Source, Request.UID, Request.bRotated, Request.Cell, Request.Slot);
    }
    if (!bMoved)
    {
        Fail(TEXT("目标空间不足或物品状态已变化"));
        return;
    }

    // 等两个容器的最终状态都提交后再更新容器版本并广播给观察者。
    if (SourceChest)
    {
        SourceChest->SyncLoot();
        SourceChest->NotifyObservers();
    }
    if (TargetChest)
    {
        TargetChest->SyncLoot();
        TargetChest->NotifyObservers();
    }
    if (SourceGround && IsValid(SourceGround)) SourceGround->Sync();

    FRaidItemTransferResult Result = BuildTransferResult(Request, true, FString(), Source, Target,
        SourceChest ? SourceChest->LootVersion : SourceVersion,
        TargetChest ? TargetChest->LootVersion : TargetVersion,
        SourceChest ? SourceChest : TargetChest, SourceGround);
    LastTransferRequestId = Request.RequestId;
    SendTransferResult(Result);
}

void ARuinsMapCharacter::ClientRaidTransferResult_Implementation(FRaidItemTransferResult Result)
{
    if (Result.SelfVersion > 0) RaidInventoryVersion = Result.SelfVersion;
    if (Result.From.Kind == ERaidContainerKind::Self || Result.To.Kind == ERaidContainerKind::Self)
        ClientRaidInventoryVersion = Result.SelfVersion;
    if (Result.Chest)
    {
        if (!Result.Chest->Loot->ItemTable)
            Result.Chest->Loot->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        if (Result.From.Kind == ERaidContainerKind::Chest) Result.Chest->Loot->LoadContents(Result.FromItems);
        if (Result.To.Kind == ERaidContainerKind::Chest) Result.Chest->Loot->LoadContents(Result.ToItems);
        Result.Chest->LootVersion = Result.From.Kind == ERaidContainerKind::Chest ? Result.FromVersion : Result.ToVersion;
        Result.Chest->SnapshotVersion = Result.Chest->LootVersion;
    }
    if (Result.Ground && IsValid(Result.Ground))
    {
        if (!Result.Ground->Items->ItemTable)
            Result.Ground->Items->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        Result.Ground->Items->LoadContents(Result.From.Kind == ERaidContainerKind::Ground ? Result.FromItems : Result.ToItems);
        Result.Ground->SnapshotVersion = Result.From.Kind == ERaidContainerKind::Ground ? Result.FromVersion : Result.ToVersion;
    }
    if (Result.From.Kind == ERaidContainerKind::Self || Result.To.Kind == ERaidContainerKind::Self)
        InventoryComponent->LoadContents(Result.SelfItems);
    if (!Result.bSuccess && !Result.Reason.IsEmpty()) ShowNotice(Result.Reason);
}
