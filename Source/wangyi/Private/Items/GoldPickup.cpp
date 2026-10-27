// 系统: B 交互与局内金币
// 职责: 实现金币拾取的一次性判定、加款和反馈事件。
// 信号: GoldPickupCollected。
// 方法: TryCollect 供交互接口调用，也可用于隔离测试。
// 依赖: URunLootComponent 是金币唯一写入口。

#include "Items/GoldPickup.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Inventory/RunLootComponent.h"

AGoldPickup::AGoldPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	RootComponent = InteractionBounds;
	InteractionBounds->SetBoxExtent(FVector(30.f, 30.f, 30.f));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	GoldMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GoldMesh"));
	GoldMesh->SetupAttachment(InteractionBounds);
	GoldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AGoldPickup::CanInteract_Implementation(AActor* Interactor) const
{
	const URunLootComponent* RunLoot = FindRunLoot(Interactor);
	return !bCollected && GoldAmount > 0 && RunLoot && !RunLoot->IsFinalized();
}

FText AGoldPickup::GetPrompt_Implementation(AActor* Interactor) const
{
	if (bCollected)
	{
		return CollectedPrompt;
	}
	const URunLootComponent* RunLoot = FindRunLoot(Interactor);
	if (!RunLoot || RunLoot->IsFinalized())
	{
		return UnavailablePrompt;
	}
	return ReadyPrompt;
}

bool AGoldPickup::Interact_Implementation(AActor* Interactor)
{
	return TryCollect(Interactor);
}

bool AGoldPickup::TryCollect(AActor* Collector)
{
	if (!CanInteract_Implementation(Collector))
	{
		return false;
	}

	URunLootComponent* RunLoot = FindRunLoot(Collector);
	if (!RunLoot || !RunLoot->AddGold(GoldAmount))
	{
		return false;
	}

	bCollected = true;
	GoldPickupCollected.Broadcast(this, Collector, GoldAmount);
	CollectedFeedback(Collector);
	if (bDestroyAfterPickup)
	{
		Destroy();
	}
	return true;
}

URunLootComponent* AGoldPickup::FindRunLoot(AActor* Actor) const
{
	return IsValid(Actor)
		? Actor->FindComponentByClass<URunLootComponent>()
		: nullptr;
}
