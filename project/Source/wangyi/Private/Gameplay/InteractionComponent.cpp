#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Interaction/IInteractableInterface.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "CollisionQueryParams.h"

namespace
{
// 没有碰撞的交互对象（宝箱、地面物品、金币、祭坛）用相机射线与交互位置求交。
// 这个半径是准星到交互点的容差，不是扫描半径。
constexpr float AimRadius = 60.f;
// 容器外观、地面等紧贴目标的命中点视为目标自身，不算遮挡。
constexpr float TargetSurfaceAllowance = 50.f;

// 新接口 IInteractable 是玩家 E 链路的主口径；地图上既有的 AExtractionChest 等仍实现旧
// IInteractableInterface。这里做一层只读适配，避免给同一 Actor 同时挂两套同名 BlueprintNativeEvent
// （UHT 会冲突），也不改动旧接口本身。
bool SupportsInteraction(AActor* Actor)
{
    return Actor && (Actor->Implements<UInteractable>() || Actor->Implements<UInteractableInterface>());
}

bool CanInteractWith(AActor* Target, AActor* Interactor)
{
    if (!Target) return false;
    if (Target->Implements<UInteractable>())
        return IInteractable::Execute_CanInteract(Target, Interactor);
    if (Target->Implements<UInteractableInterface>())
        return IInteractableInterface::Execute_CanInteract(Target, Interactor);
    return false;
}

FString InteractionTextOf(AActor* Target, AActor* Interactor)
{
    if (!Target) return FString();
    if (Target->Implements<UInteractable>())
        return IInteractable::Execute_GetInteractionText(Target, Interactor);
    if (Target->Implements<UInteractableInterface>())
    {
        const FString Text = IInteractableInterface::Execute_GetPrompt(Target).ToString();
        // 旧接口的提示不带按键前缀，HUD 只识别 "E  " 开头的提示。
        return Text.IsEmpty() || Text.StartsWith(TEXT("E  ")) ? Text : FString::Printf(TEXT("E  %s"), *Text);
    }
    return FString();
}

float InteractionRadiusOf(AActor* Target)
{
    if (!Target) return 0.f;
    if (Target->Implements<UInteractable>())
        return IInteractable::Execute_GetInteractionRadius(Target);
    // 旧接口没有半径；地图容器/金币的旧 CanInteract 都按约 200cm 判定。
    return Target->Implements<UInteractableInterface>() ? 200.f : 0.f;
}

FVector InteractionLocationOf(AActor* Target)
{
    if (!Target) return FVector::ZeroVector;
    if (Target->Implements<UInteractable>())
    {
        const FVector Location = IInteractable::Execute_GetInteractionLocation(Target);
        return Location.IsNearlyZero() ? Target->GetActorLocation() : Location;
    }
    return Target->GetActorLocation();
}

void ExecuteInteraction(AActor* Target, AActor* Interactor)
{
    if (!Target) return;
    if (Target->Implements<UInteractable>())
        IInteractable::Execute_Interact(Target, Interactor);
    else if (Target->Implements<UInteractableInterface>())
        IInteractableInterface::Execute_Interact(Target, Interactor);
}

AActor* ResolveInteractableFromHit(AActor* HitActor)
{
    for (int32 Depth = 0; HitActor && Depth < 4; ++Depth)
    {
        if (SupportsInteraction(HitActor)) return HitActor;
        if (AActor* Owner = HitActor->GetOwner(); SupportsInteraction(Owner)) return Owner;
        HitActor = HitActor->GetAttachParentActor();
    }
    return nullptr;
}

bool IsOccluded(UWorld* World, AActor* Owner, AActor* Target, const FVector& Origin,
    const FVector& TargetLocation)
{
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractOcclusion), false, Owner);
    Query.AddIgnoredActor(Target);
    if (!World->LineTraceSingleByChannel(Hit, Origin, TargetLocation, ECC_Visibility, Query))
        return false;

    AActor* HitActor = Hit.GetActor();
    if (!HitActor || HitActor == Owner || HitActor == Target ||
        HitActor->IsAttachedTo(Target) || HitActor->GetOwner() == Target)
        return false;
    // 宝箱外观是独立 Actor；命中后仍允许选中真正的容器。
    if (HitActor->ActorHasTag(TEXT("RuinsLootVisual")) &&
        FVector::DistSquared(Hit.ImpactPoint, TargetLocation) <= FMath::Square(150.f))
        return false;
    // 地面、容器底座等紧贴目标的命中点属于目标表面。
    if (FVector::DistSquared(Hit.ImpactPoint, TargetLocation) <= FMath::Square(TargetSurfaceAllowance))
        return false;
    return true;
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
    if (UWorld* World = GetWorld())
    {
        // 只缓存引用，不改变任何 Actor 的碰撞；用于射线与无碰撞交互对象求交。
        for (TActorIterator<AActor> It(World); It; ++It) RegisterCandidate(*It);
        ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
            FOnActorSpawned::FDelegate::CreateUObject(this, &UInteractionComponent::HandleActorSpawned));
        FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UInteractionComponent::HandleLevelAdded);
    }
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        if (ActorSpawnedHandle.IsValid()) World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
    }
    ActorSpawnedHandle.Reset();
    FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
    Candidates.Reset();
    CurrentTarget.Reset();
    CurrentPrompt.Reset();
    OnInteractionRequested.Clear();
    RequestIdAllocator.Unbind();
    Super::EndPlay(EndPlayReason);
}

void UInteractionComponent::RegisterCandidate(AActor* Actor)
{
    if (!IsValid(Actor) || !SupportsInteraction(Actor)) return;
    for (const TWeakObjectPtr<AActor>& Existing : Candidates)
        if (Existing.Get() == Actor) return;
    Candidates.Add(Actor);
}

void UInteractionComponent::HandleActorSpawned(AActor* Actor)
{
    if (Actor && Actor->GetWorld() == GetWorld()) RegisterCandidate(Actor);
}

void UInteractionComponent::HandleLevelAdded(ULevel* Level, UWorld* World)
{
    if (!Level || World != GetWorld()) return;
    for (AActor* Actor : Level->Actors) RegisterCandidate(Actor);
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

    // 统一从相机视线发射射线：玩家瞄准什么就提示什么。
    FVector Eye;
    FRotator Aim;
    Controller->GetPlayerViewPoint(Eye, Aim);
    const FVector Direction = Aim.Vector();

    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(InteractTrace), false, Owner);
    const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye,
        Eye + Direction * TraceDistance, ECC_Visibility, Query);
    AActor* HitTarget = bHit ? ResolveInteractableFromHit(Hit.GetActor()) : nullptr;
    const float HitDistance = bHit ? Hit.Distance : TNumericLimits<float>::Max();
    if (HitTarget && !CanInteractWith(HitTarget, Owner)) HitTarget = nullptr;

    // 没有碰撞的交互对象：同一条相机射线与它们的交互位置求交，不做全场景扫描。
    AActor* RayTarget = nullptr;
    float RayDistance = TNumericLimits<float>::Max();
    for (int32 Index = Candidates.Num() - 1; Index >= 0; --Index)
    {
        AActor* Candidate = Candidates[Index].Get();
        if (!Candidate) continue; // 失效引用直接跳过；列表只保存弱引用，不做额外分配。
        if (Candidate == Owner || Candidate == HitTarget || !SupportsInteraction(Candidate)) continue;
        if (!CanInteractWith(Candidate, Owner)) continue;

        const FVector Location = InteractionLocationOf(Candidate);
        FVector Closest;
        FMath::SphereDistToLine(Location, AimRadius, Eye, Direction, Closest);
        if (FVector::DistSquared(Closest, Location) > FMath::Square(AimRadius)) continue;
        const float Along = FVector::DotProduct(Closest - Eye, Direction);
        if (Along <= 0.f || Along >= RayDistance || Along > TraceDistance) continue;
        if (IsOccluded(GetWorld(), Owner, Candidate, Eye, Location)) continue;

        RayDistance = Along;
        RayTarget = Candidate;
    }

    AActor* Target = RayTarget && (!HitTarget || RayDistance < HitDistance) ? RayTarget : HitTarget;
    if (!Target) return false;

    // 与服务器使用同一距离公式，避免射线比目标交互半径更长时提示出会被拒绝的目标。
    const float Reach = InteractionRadiusOf(Target) + ServerRangePadding;
    if (FVector::DistSquared(Owner->GetActorLocation(), InteractionLocationOf(Target)) > FMath::Square(Reach))
        return false;

    const FString Prompt = InteractionTextOf(Target, Owner);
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
    ExecuteInteraction(Candidate, Owner);
    ActiveRequestId = 0;
    return true;
}

bool UInteractionComponent::ValidateAuthorityTarget(AActor* Candidate) const
{
    AActor* Owner = GetOwner();
    UWorld* World = GetWorld();
    if (!Owner || !Owner->HasAuthority() || !World) return false;
    if (!IsValid(Candidate) || !SupportsInteraction(Candidate)) return false;

    // 目标自身的资格检查（是否上锁、是否已开启、玩家是否存活等）。
    if (!CanInteractWith(Candidate, Owner)) return false;

    const FVector TargetLocation = InteractionLocationOf(Candidate);
    const float Radius = InteractionRadiusOf(Candidate) + ServerRangePadding;
    if (FVector::DistSquared(Owner->GetActorLocation(), TargetLocation) > FMath::Square(Radius))
        return false;

    // 服务器没有客户端的相机视角，用角色眼睛复验遮挡；容器外观等代理模型不算遮挡。
    const FVector Eye = Owner->GetActorLocation() + FVector(0.f, 0.f, 35.f);
    if (IsOccluded(World, Owner, Candidate, Eye, TargetLocation)) return false;

    // 防止同一客户端在一帧内重复提交交互。
    if (World->GetTimeSeconds() - LastAuthoritySeconds < MinInteractInterval) return false;
    return true;
}
