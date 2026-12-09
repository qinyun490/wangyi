#include "Items/ItemPickup.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "Inventory/InventoryComponent.h"
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"

AItemPickup::AItemPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Mesh);
	Trigger->SetSphereRadius(100.f);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AItemPickup::OnOverlapBegin);
}

void AItemPickup::OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority()) return;
	if (const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
		if (!Mode->IsRunning() || OtherActor != Mode->GetRunPlayer()) return;
	ACharacter* Ch = Cast<ACharacter>(OtherActor);
	if (!Ch)
	{
		return;
	}
	UInventoryComponent* Inv = Ch->FindComponentByClass<UInventoryComponent>();
	if (!Inv)
	{
		return;
	}

	// 自动找空位放入，放得下才销毁掉落物
	int32 NewUID = Inv->AddItemAuto(ItemID, StackCount);
	if (NewUID != -1)
	{
		Destroy();
	}
}
