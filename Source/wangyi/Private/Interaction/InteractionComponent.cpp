#include "Interaction/InteractionComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/InteractableInterface.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshInteraction();
}

void UInteractionComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	RefreshAccumulator += DeltaTime;
	if (RefreshAccumulator >= PromptRefreshInterval)
	{
		RefreshAccumulator = 0.f;
		RefreshInteraction();
	}
}

void UInteractionComponent::RefreshInteraction()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		SetCurrentTarget(nullptr, FText::GetEmpty());
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	if (APawn* OwnerPawn = Cast<APawn>(Owner))
	{
		if (APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController()))
		{
			PC->GetPlayerViewPoint(ViewLocation, ViewRotation);
		}
		else
		{
			Owner->GetActorEyesViewPoint(ViewLocation, ViewRotation);
		}
	}
	else
	{
		Owner->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	}

	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * MaxInteractionDistance;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(InteractionTrace), false, Owner);
	FHitResult Hit;

	AActor* FoundTarget = nullptr;
	if (World->LineTraceSingleByChannel(
		Hit, ViewLocation, TraceEnd, ECC_Visibility, QueryParams))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->Implements<UInteractableInterface>())
		{
			FoundTarget = HitActor;
		}
	}

	if (!FoundTarget)
	{
		SetCurrentTarget(nullptr, FText::GetEmpty());
		return;
	}

	const FText Prompt = IInteractableInterface::Execute_GetPrompt(FoundTarget, Owner);
	SetCurrentTarget(FoundTarget, Prompt);
}

bool UInteractionComponent::TryInteract()
{
	RefreshInteraction();
	if (!CanOwnerInteractWith(CurrentInteractable))
	{
		return false;
	}

	const bool bInteracted =
		IInteractableInterface::Execute_Interact(CurrentInteractable, GetOwner());
	RefreshInteraction();
	return bInteracted;
}

bool UInteractionComponent::CanOwnerInteractWith(AActor* Target) const
{
	if (!IsValid(Target) || !Target->Implements<UInteractableInterface>())
	{
		return false;
	}
	return IInteractableInterface::Execute_CanInteract(Target, GetOwner());
}

void UInteractionComponent::SetCurrentTarget(AActor* NewTarget, const FText& NewPrompt)
{
	if (CurrentInteractable == NewTarget && CurrentPrompt.EqualTo(NewPrompt))
	{
		return;
	}

	CurrentInteractable = NewTarget;
	CurrentPrompt = NewPrompt;
	OnInteractionTargetChanged.Broadcast(CurrentInteractable, CurrentPrompt);
}
