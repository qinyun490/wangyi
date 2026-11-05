#include "Components/MJInteractionComponent.h"

#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Interaction/IInteractableInterface.h"

UMJInteractionComponent::UMJInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

AActor* UMJInteractionComponent::TraceForInteractable()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return nullptr;
	}

	// 优先用控制者视点（准星）；没有控制器时退回角色自身朝向
	FVector ViewLocation = Owner->GetActorLocation();
	FRotator ViewRotation = Owner->GetActorRotation();
	if (const APawn* OwnerPawn = Cast<APawn>(Owner))
	{
		if (AController* OwnerController = OwnerPawn->GetController())
		{
			OwnerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
		}
	}

	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * InteractionDistance;

	FHitResult Hit;
	FCollisionQueryParams Params(FName(TEXT("MJInteractionTrace")), false, Owner);

	AActor* Found = nullptr;
	if (World->LineTraceSingleByChannel(Hit, ViewLocation, TraceEnd, ECC_Visibility, Params))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor->GetClass()->ImplementsInterface(UInteractableInterface::StaticClass()))
		{
			Found = HitActor;
		}
	}

	// 只在目标真的换人时广播，避免每帧刷屏
	if (Found != CurrentInteractable)
	{
		CurrentInteractable = Found;
		OnInteractableChanged.Broadcast(CurrentInteractable);
	}

	return CurrentInteractable;
}

FText UMJInteractionComponent::GetCurrentPrompt() const
{
	if (CurrentInteractable && CurrentInteractable->GetClass()->ImplementsInterface(UInteractableInterface::StaticClass()))
	{
		return IInteractableInterface::Execute_GetPrompt(CurrentInteractable);
	}
	return FText::GetEmpty();
}

bool UMJInteractionComponent::Interact()
{
	AActor* Target = TraceForInteractable();
	if (!Target)
	{
		return false;
	}

	AActor* Interactor = GetOwner();
	if (!IInteractableInterface::Execute_CanInteract(Target, Interactor))
	{
		return false;
	}

	IInteractableInterface::Execute_Interact(Target, Interactor);
	return true;
}

void UMJInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TraceForInteractable();
}
