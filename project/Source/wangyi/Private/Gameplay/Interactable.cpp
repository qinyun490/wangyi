#include "Gameplay/Interactable.h"

bool IInteractable::CanInteract_Implementation(AActor* Interactor)
{
    return Interactor != nullptr;
}

FString IInteractable::GetInteractionText_Implementation(AActor* Interactor)
{
    return FString();
}

void IInteractable::Interact_Implementation(AActor* Interactor)
{
    // 默认不执行任何业务；具体对象必须覆盖。
}

float IInteractable::GetInteractionRadius_Implementation()
{
    return 250.f;
}

FVector IInteractable::GetInteractionLocation_Implementation()
{
    // 零向量表示未指定，由 UInteractionComponent 回退到 Actor 原点。
    return FVector::ZeroVector;
}
