#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "CollisionQueryParams.h"

UInteractionComponent::UInteractionComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = true;
    // Server RPC 需要组件本身参与复制，才能通过拥有者连接路由到服务器。
    SetIsReplicatedByDefault(true);
}

void UInteractionComponent::BeginPlay()
{
    Super::BeginPlay();
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CurrentTarget.Reset();
    CurrentPrompt.Reset();
    OnInteractionRequested.Clear();
    RequestIdAllocator.Unbind();
    Super::EndPlay(EndPlayReason);
}

bool UInteractionComponent::IsLocallyControlled() const
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    return Pawn && Pawn->IsLocallyControlled();
}

void UInteractionComponent::SetInteractionEnabled(bool bEnabled)
{
    if (bInteractionEnabled == bEnabled) return;
    bInteractionEnabled = bEnabled;
    if (!bEnabled)
    {
        CurrentTarget.Reset();
        CurrentPrompt.Reset();
    }
    else
    {
        Refresh();
    }
}

void UInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bInteractionEnabled || !IsLocallyControlled()) return;

    RefreshCountdown -= DeltaTime;
    if (RefreshCountdown <= 0.f)
    {
        Refresh();
        RefreshCountdown = FMath::Max(0.02f, RefreshInterval);
    }
}

void UInteractionComponent::Refresh()
{
    if (!bInteractionEnabled || !IsLocallyControlled() || !GetWorld()) return;
    AActor* Target = nullptr;
    FString Prompt;
    if (DetectTarget(Target, Prompt))
    {
        CurrentTarget = Target;
        CurrentPrompt = MoveTemp(Prompt);
    }
    else
    {
        CurrentTarget.Reset();
        CurrentPrompt.Reset();
    }
}

bool UInteractionComponent::DetectTarget(AActor*& OutTarget, FString& OutPrompt) const
{
    OutTarget = nullptr;
    OutPrompt.Reset();

    AActor* Owner = GetOwner();
    if (!Owner || !GetWorld()) return false;

    auto ResolveLocation = [](AActor* Target)
    {
        const FVector Location = IInteractable::Execute_GetInteractionLocation(Target);
        return Location.IsNearlyZero() ? Target->GetActorLocation() : Location;
    };

    if (Detection == EInteractionDetection::ViewTrace)
    {
        // 射线从本地相机出发：玩家瞄准什么就提示什么，不会隔墙交互。
        const APawn* Pawn = Cast<APawn>(Owner);
        AController* Controller = Pawn ? Pawn->GetController() : nullptr;
        if (!Controller) return false;

        FVector Eye;
        FRotator Aim;
        Controller->GetPlayerViewPoint(Eye, Aim);
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractTrace), false, Owner);
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Aim.Vector() * TraceDistance, ECC_Visibility, Query))
            return false;

        // 命中门扇、展示模型等附属 Actor 时，向上找真正实现接口的对象。
        AActor* HitActor = Hit.GetActor();
        for (int32 Depth = 0; HitActor && Depth < 3; ++Depth)
        {
            if (HitActor->Implements<UInteractable>())
            {
                OutTarget = HitActor;
                break;
            }
            HitActor = HitActor->GetAttachParentActor();
        }
        if (!OutTarget || !IInteractable::Execute_CanInteract(OutTarget, Owner)) return false;
        OutPrompt = IInteractable::Execute_GetInteractionText(OutTarget, Owner);
        return !OutPrompt.IsEmpty();
    }

    // 邻近扫描：与旧遗迹交互逻辑一致，取范围内最近的可交互对象。
    float BestDistance = TNumericLimits<float>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Candidate = *It;
        if (!Candidate || Candidate == Owner || !Candidate->Implements<UInteractable>()) continue;
        if (!IInteractable::Execute_CanInteract(Candidate, Owner)) continue;
        const float Distance = FVector::Dist(Owner->GetActorLocation(), ResolveLocation(Candidate));
        if (Distance > ScanRadius || Distance >= BestDistance) continue;
        BestDistance = Distance;
        OutTarget = Candidate;
    }
    if (!OutTarget) return false;
    OutPrompt = IInteractable::Execute_GetInteractionText(OutTarget, Owner);
    return !OutPrompt.IsEmpty();
}

int32 UInteractionComponent::TryInteract()
{
    AActor* Owner = GetOwner();
    if (!bInteractionEnabled || !Owner || !IsLocallyControlled()) return 0;

    // 以服务器/本地权威的最新检测结果为准再提交，避免使用过期的每帧缓存。
    Refresh();
    AActor* Target = CurrentTarget.Get();
    if (!Target) return 0;

    const int32 RequestId = RequestIdAllocator.IsBound() ? RequestIdAllocator.Execute() : ++NextLocalRequestId;
    OnInteractionRequested.Broadcast(RequestId, Target);

    if (Owner->HasAuthority())
    {
        // 单机与监听服主机：本地就是权威端，直接走同一套校验和业务入口。
        return HandleAuthorityInteract(Target, RequestId) ? RequestId : 0;
    }
    ServerInteract(Target, RequestId);
    return RequestId;
}

void UInteractionComponent::ServerInteract_Implementation(AActor* Candidate, int32 RequestId)
{
    // 服务器只把客户端提交的 Actor 当作候选目标，随后用服务器上的角色状态重新验证。
    HandleAuthorityInteract(Candidate, RequestId);
}

bool UInteractionComponent::HandleAuthorityInteract(AActor* Candidate, int32 RequestId)
{
    if (!ValidateAuthorityTarget(Candidate)) return false;

    AActor* Owner = GetOwner();
    LastAuthoritySeconds = GetWorld()->GetTimeSeconds();
    ActiveRequestId = RequestId;
    IInteractable::Execute_Interact(Candidate, Owner);
    ActiveRequestId = 0;
    return true;
}

bool UInteractionComponent::ValidateAuthorityTarget(AActor* Candidate) const
{
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority() || !GetWorld()) return false;
    if (!IsValid(Candidate) || !Candidate->Implements<UInteractable>()) return false;

    // 目标自身的资格检查（是否上锁、是否已开启、玩家是否存活等）。
    if (!IInteractable::Execute_CanInteract(Candidate, Owner)) return false;

    const FVector TargetLocation = [Candidate]()
    {
        const FVector Location = IInteractable::Execute_GetInteractionLocation(Candidate);
        return Location.IsNearlyZero() ? Candidate->GetActorLocation() : Location;
    }();
    const float Radius = IInteractable::Execute_GetInteractionRadius(Candidate) + ServerRangePadding;
    if (FVector::DistSquared(Owner->GetActorLocation(), TargetLocation) > FMath::Square(Radius))
        return false;

    // 视线相机在客户端，服务器没有相同的视角；营地的视线复验从角色眼睛发出。
    // 遗迹的邻近交互各自在 CanInteract（箱子/地面物品）内做遮挡检查，这里不重复。
    if (Detection == EInteractionDetection::ViewTrace)
    {
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractValidate), false, Owner);
        Query.AddIgnoredActor(Candidate);
        const FVector Eye = Owner->GetActorLocation() + FVector(0.f, 0.f, 35.f);
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, TargetLocation, ECC_Visibility, Query))
        {
            AActor* HitActor = Hit.GetActor();
            if (HitActor && HitActor != Owner && !HitActor->IsAttachedTo(Candidate) &&
                !HitActor->ActorHasTag(TEXT("RuinsLootVisual")))
                return false;
        }
    }

    // 防止同一客户端在一帧内重复提交交互。
    if (GetWorld()->GetTimeSeconds() - LastAuthoritySeconds < MinInteractInterval) return false;
    return true;
}
