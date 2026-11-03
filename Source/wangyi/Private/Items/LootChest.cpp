#include "Items/LootChest.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ChestData.h"

ALootChest::ALootChest()
{
	PrimaryActorTick.bCanEverTick = false;

	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	RootComponent = InteractionBounds;
	InteractionBounds->SetBoxExtent(FVector(60.f, 60.f, 45.f));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	ChestMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChestMesh"));
	ChestMesh->SetupAttachment(InteractionBounds);
	ChestMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool ALootChest::CanInteract_Implementation(AActor* Interactor) const
{
	if (bOpened || bLocked || !ChestData || !IsValid(Interactor))
	{
		return false;
	}

	const UInventoryComponent* Inventory =
		Interactor->FindComponentByClass<UInventoryComponent>();
	return Inventory && HasRoomForAllLoot(Interactor);
}

FText ALootChest::GetPrompt_Implementation(AActor* Interactor) const
{
	if (bOpened)
	{
		return FText::FromString(TEXT("宝箱已开启"));
	}
	if (bLocked)
	{
		return FText::FromString(TEXT("宝箱已锁定，需先开启关联宝箱"));
	}
	if (!ChestData)
	{
		return FText::FromString(TEXT("宝箱尚未配置"));
	}
	if (!HasRoomForAllLoot(Interactor))
	{
		return FText::FromString(TEXT("背包空间不足"));
	}
	return FText::FromString(TEXT("按 E 开启宝箱"));
}

bool ALootChest::Interact_Implementation(AActor* Interactor)
{
	return TryOpen(Interactor);
}

bool ALootChest::TryOpen(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return false;
	}

	UInventoryComponent* Inventory =
		Interactor->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}

	// 先标记，防止 ItemQuantityChanged 监听者在开箱过程中重入。
	bOpened = true;
	for (const FChestLootEntry& Entry : ChestData->LootEntries)
	{
		if (Entry.ItemID.IsNone() || Entry.Quantity <= 0)
		{
			continue;
		}

		// HasRoomForAllLoot 已做原子预检，这里正常情况下不会失败。
		if (Inventory->AddItemAuto(Entry.ItemID, Entry.Quantity) == -1)
		{
			UE_LOG(LogTemp, Error,
				TEXT("LootChest %s failed to add preflighted loot %s x%d"),
				*GetName(), *Entry.ItemID.ToString(), Entry.Quantity);
			return false;
		}
	}

	OnLootChestOpened.Broadcast(this, Interactor);
	OnOpenedVisuals(Interactor);
	UnlockGroupTargets();

	if (ChestData->bDestroyAfterOpen)
	{
		Destroy();
	}
	return true;
}

void ALootChest::BeginPlay()
{
	Super::BeginPlay();
	bLocked = bStartsLocked;
}

bool ALootChest::Unlock()
{
	if (!bLocked || bOpened)
	{
		return false;
	}
	bLocked = false;
	OnUnlockedVisuals();
	return true;
}

void ALootChest::ResetChest()
{
	bOpened = false;
	bLocked = bStartsLocked;
}

void ALootChest::UnlockGroupTargets()
{
	UWorld* World = GetWorld();
	if (UnlocksGroup.IsNone() || !World)
	{
		return;
	}
	// 只解锁不开启，且 Unlock 自带幂等判断，因此连锁不会递归或循环触发。
	for (TActorIterator<ALootChest> It(World); It; ++It)
	{
		ALootChest* Other = *It;
		if (Other != this && Other->GroupID == UnlocksGroup)
		{
			Other->Unlock();
		}
	}
}

bool ALootChest::HasRoomForAllLoot(AActor* Interactor) const
{
	if (!ChestData || !IsValid(Interactor))
	{
		return false;
	}

	const UInventoryComponent* Inventory =
		Interactor->FindComponentByClass<UInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}

	TArray<FItemGrant> Grants;
	Grants.Reserve(ChestData->LootEntries.Num());
	for (const FChestLootEntry& Entry : ChestData->LootEntries)
	{
		if (!Entry.ItemID.IsNone() && Entry.Quantity > 0)
		{
			FItemGrant Grant;
			Grant.ItemID = Entry.ItemID;
			Grant.Quantity = Entry.Quantity;
			Grants.Add(Grant);
		}
	}
	return Inventory->CanAddItems(Grants);
}
