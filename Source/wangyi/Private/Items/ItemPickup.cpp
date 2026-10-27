// 系统: B 交互与物品搜集
// 职责: 实现物品拾取的容量判断、一次性领取与反馈广播。
// 信号: ItemPickupCollected。
// 方法: TryPickup 供交互接口调用，也可用于隔离测试。
// 依赖: UInventoryComponent 是物品唯一写入口。

#include "Items/ItemPickup.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Inventory/InventoryComponent.h"

AItemPickup::AItemPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;

	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(Mesh);
	InteractionBounds->SetBoxExtent(FVector(35.f, 35.f, 35.f));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Mesh);
	Trigger->SetSphereRadius(100.f);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AItemPickup::OnOverlapBegin);
}

void AItemPickup::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
	bool bFromSweep, const FHitResult& SweepResult)
{
	if (bAutoPickupOnOverlap)
	{
		TryPickup(OtherActor);
	}
}

bool AItemPickup::CanInteract_Implementation(AActor* Interactor) const
{
	if (bCollected || ItemID.IsNone() || StackCount <= 0 || !IsValid(Interactor))
	{
		return false;
	}

	const UInventoryComponent* Inventory =
		Interactor->FindComponentByClass<UInventoryComponent>();
	return Inventory && Inventory->CanAddItemQuantity(ItemID, StackCount);
}

FText AItemPickup::GetPrompt_Implementation(AActor* Interactor) const
{
	if (bCollected)
	{
		return CollectedPrompt;
	}

	const UInventoryComponent* Inventory = IsValid(Interactor)
		? Interactor->FindComponentByClass<UInventoryComponent>()
		: nullptr;
	if (!Inventory)
	{
		return FText::GetEmpty();
	}
	return Inventory->CanAddItemQuantity(ItemID, StackCount)
		? PickupPrompt
		: InventoryFullPrompt;
}

bool AItemPickup::Interact_Implementation(AActor* Interactor)
{
	return TryPickup(Interactor);
}

bool AItemPickup::TryPickup(AActor* Collector)
{
	if (!CanInteract_Implementation(Collector))
	{
		return false;
	}

	UInventoryComponent* Inventory =
		Collector->FindComponentByClass<UInventoryComponent>();
	if (!Inventory || Inventory->AddItemAuto(ItemID, StackCount) == -1)
	{
		return false;
	}

	bCollected = true;
	ItemPickupCollected.Broadcast(this, Collector, StackCount);
	PickedUpFeedback(Collector);
	if (bDestroyAfterPickup)
	{
		Destroy();
	}
	return true;
}
