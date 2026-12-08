#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "CollisionQueryParams.h"

namespace
{
// 命中独立摆放的宝箱外观时，只在命中点附近解析真正的容器，不做全场景扫描。
constexpr float LootVisualProxyRadius = 150.f;

FVector InteractionLocationOf(AActor* Target)
{
    const FVector Location = IInteractable::Execute_GetInteractionLocation(Target);
    return Location.IsNearlyZero() ? Target->GetActorLocation() : Location;
}

AActor* ResolveInteractableFromHit(AActor* HitActor)
{
    for (int32 Depth = 0; HitActor && Depth < 4; ++Depth)
    {
        if (HitActor->Implements<UInteractable>()) return HitActor;
        if (AActor* Owner = HitActor->GetOwner(); Owner && Owner->Implements<UInteractable>()) return Owner;
        HitActor = HitActor->GetAttachParentActor();
    }
    return nullptr;
}

AActor* ResolveProxiedInteractable(UWorld* World, const FVector& Point, AActor* Interactor)
{
    if (!World) return nullptr;
    TArray<FOverlapResult> Overlaps;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractProxy), false, Interactor);
    if (!World->OverlapMultiByObjectType(Overlaps, Point, FQuat::Identity, Objects,
        FCollisionShape::MakeSphere(LootVisualProxyRadius), Params))
        return nullptr;

    AActor* Best = nullptr;
    float BestDistance = TNumericLimits<float>::Max();
    for (const FOverlapResult& Overlap : Overlaps)
    {
        AActor* Candidate = Overlap.GetActor();
        if (!Candidate || !Candidate->Implements<UInteractable>()) continue;
        if (!IInteractable::Execute_CanInteract(Candidate, Interactor)) continue;
        const float Distance = FVector::Dist(Point, InteractionLocationOf(Candidate));
        if (Distance < BestDistance)
        {
            BestDistance = Distance;
            Best = Candidate;
        }
    }
    return Best;
}
}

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
    const APawn* Pawn = Cast<APawn>(Owner);
    AController* Controller = Pawn ? Pawn->GetController() : nullptr;
    if (!Owner || !Controller || !GetWorld()) return false;

    // 统一从相机视线发射射线：玩家瞄准什么就提示什么，不会隔墙或绕到背后交互。
    FVector Eye;
    FRotator Aim;
    Controller->GetPlayerViewPoint(Eye, Aim);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractTrace), false, Owner);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Aim.Vector() * TraceDistance, ECC_Visibility, Query))
        return false;

    AActor* Target = ResolveInteractableFromHit(Hit.GetActor());
    // 宝箱外观可能是独立 Actor，用命中点附近的小范围重叠解析到真正的容器。
    if (!Target && Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual")))
        Target = ResolveProxiedInteractable(GetWorld(), Hit.ImpactPoint, Owner);
    if (!Target || !IInteractable::Execute_CanInteract(Target, Owner)) return false;

    // 与服务器使用同一距离公式，避免射线比目标交互半径更长时提示出会被服务器拒绝的目标。
    const float Reach = IInteractable::Execute_GetInteractionRadius(Target) + ServerRangePadding;
    if (FVector::DistSquared(Owner->GetActorLocation(), InteractionLocationOf(Target)) > FMath::Square(Reach))
        return false;

    const FString Prompt = IInteractable::Execute_GetInteractionText(Target, Owner);
    if (Prompt.IsEmpty()) return false;

    OutTarget = Target;
    OutPrompt = Prompt;
    return true;
}

int32 UInteractionComponent::TryInteract()
{
    AActor* Owner = GetOwner();
    if (!bInteractionEnabled || !Owner || !IsLocallyControlled()) return 0;

    // 以本地重新检测的结果为准再提交，避免使用过期的每帧缓存。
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
    UWorld* World = GetWorld();
    if (!Owner || !Owner->HasAuthority() || !World) return false;
    if (!IsValid(Candidate) || !Candidate->Implements<UInteractable>()) return false;

    // 目标自身的资格检查（是否上锁、是否已开启、玩家是否存活等）。
    if (!IInteractable::Execute_CanInteract(Candidate, Owner)) return false;

    const FVector TargetLocation = InteractionLocationOf(Candidate);
    const float Radius = IInteractable::Execute_GetInteractionRadius(Candidate) + ServerRangePadding;
    if (FVector::DistSquared(Owner->GetActorLocation(), TargetLocation) > FMath::Square(Radius))
        return false;

    // 服务器没有客户端的相机视角，改用角色眼睛复验遮挡。
    // 容器外观、门扇碰撞体等代理模型属于目标本身，不应被当成遮挡物。
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractValidate), false, Owner);
    Query.AddIgnoredActor(Candidate);
    const FVector Eye = Owner->GetActorLocation() + FVector(0.f, 0.f, 35.f);
    if (World->LineTraceSingleByChannel(Hit, Eye, TargetLocation, ECC_Visibility, Query))
    {
        AActor* HitActor = Hit.GetActor();
        if (HitActor && HitActor != Owner)
        {
            const bool bSameTarget = HitActor == Candidate || HitActor->IsAttachedTo(Candidate) ||
                HitActor->GetOwner() == Candidate || HitActor == Candidate->GetOwner();
            const bool bLootVisual = HitActor->ActorHasTag(TEXT("RuinsLootVisual")) &&
                FVector::DistSquared(Hit.ImpactPoint, TargetLocation) <= FMath::Square(LootVisualProxyRadius);
            if (!bSameTarget && !bLootVisual) return false;
        }
    }

    // 防止同一客户端在一帧内重复提交交互。
    if (World->GetTimeSeconds() - LastAuthoritySeconds < MinInteractInterval) return false;
    return true;
}
