#include "Gameplay/RuinsMapDoor.h"
#include "Characters/RuinsMapCharacter.h"
#include "Game/RuinsMapGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

ARuinsMapDoor::ARuinsMapDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot")));
}

void ARuinsMapDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuinsMapDoor, bOpen);
    DOREPLIFETIME(ARuinsMapDoor, bLocked);
    DOREPLIFETIME(ARuinsMapDoor, AuthoritativeFraction);
}

void ARuinsMapDoor::OnRep_DoorState()
{
    // 客户端由 Tick 插值到复制目标；这里不直接瞬移门扇，避免跳变。
}

void ARuinsMapDoor::BeginPlay()
{
    Super::BeginPlay();
    InitializeLeaves();
}

UBoxComponent* ARuinsMapDoor::PrepareLeaf(AStaticMeshActor* Leaf, FTransform& ClosedTransform, const TCHAR* Name)
{
    if (!IsValid(Leaf) || !Leaf->GetStaticMeshComponent()->GetStaticMesh()) return nullptr;
    UStaticMeshComponent* Mesh = Leaf->GetStaticMeshComponent();
    ClosedTransform = Leaf->GetActorTransform();
    Mesh->SetMobility(EComponentMobility::Movable);
    // A box per leaf preserves the opening; a single convex collision for both leaves would seal it.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    UBoxComponent* Box = NewObject<UBoxComponent>(this, FName(Name));
    AddInstanceComponent(Box);
    Box->SetMobility(EComponentMobility::Movable);
    Box->SetupAttachment(Mesh);
    const FBox Bounds = Mesh->GetStaticMesh()->GetBoundingBox();
    Box->SetRelativeLocation(Bounds.GetCenter());
    Box->SetBoxExtent(Bounds.GetExtent().ComponentMax(FVector(2.f)));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->SetGenerateOverlapEvents(false);
    Box->SetCanEverAffectNavigation(true);
    Box->RegisterComponent();
    return Box;
}

void ARuinsMapDoor::InitializeLeaves()
{
    if (bInitialized) return;
    LeftCollision = PrepareLeaf(LeftLeaf, LeftClosed, TEXT("LeftLeafCollision"));
    RightCollision = PrepareLeaf(RightLeaf, RightClosed, TEXT("RightLeafCollision"));
    if (bUseLeafOriginsAsHinges)
    {
        if (IsValid(LeftLeaf)) LeftHingeWorld = LeftClosed.GetLocation();
        if (IsValid(RightLeaf)) RightHingeWorld = RightClosed.GetLocation();
    }
    bInitialized = true;
    OpenFraction = bLocked ? 0.f : FMath::Clamp(InitialOpenFraction, 0.f, 1.f);
    bOpen = OpenFraction > .5f;
    if (HasAuthority()) AuthoritativeFraction = OpenFraction;
    ApplyFraction(OpenFraction);
}

FTransform ARuinsMapDoor::LeafTransform(const FTransform& Closed, const FVector& Hinge, float Angle, float Fraction) const
{
    const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Angle * Fraction));
    return FTransform(Turn * Closed.GetRotation(), Hinge + Turn.RotateVector(Closed.GetLocation() - Hinge), Closed.GetScale3D());
}

void ARuinsMapDoor::ApplyFraction(float Fraction)
{
    if (IsValid(LeftLeaf)) LeftLeaf->SetActorTransform(LeafTransform(LeftClosed, LeftHingeWorld, LeftOpenAngleDegrees, Fraction), false, nullptr, ETeleportType::TeleportPhysics);
    if (IsValid(RightLeaf)) RightLeaf->SetActorTransform(LeafTransform(RightClosed, RightHingeWorld, RightOpenAngleDegrees, Fraction), false, nullptr, ETeleportType::TeleportPhysics);
}

bool ARuinsMapDoor::IsBlockedByPawn(float Fraction) const
{
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsDoorSafety), false, this);
    auto IsLeafBlocked = [&](const UBoxComponent* Box, const FTransform& Closed, const FVector& Hinge, float Angle)
    {
        if (!Box) return false;
        const FTransform Transform = LeafTransform(Closed, Hinge, Angle, Fraction);
        const FVector Center = Transform.TransformPosition(Box->GetRelativeLocation());
        const FVector Extent = Box->GetUnscaledBoxExtent() * Transform.GetScale3D().GetAbs();
        return GetWorld()->OverlapAnyTestByObjectType(Center, Transform.GetRotation(), Objects, FCollisionShape::MakeBox(Extent), Query);
    };
    return IsLeafBlocked(LeftCollision, LeftClosed, LeftHingeWorld, LeftOpenAngleDegrees)
        || IsLeafBlocked(RightCollision, RightClosed, RightHingeWorld, RightOpenAngleDegrees);
}

void ARuinsMapDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bInitialized) return;
    if (!HasAuthority())
    {
        // 跟随服务器权威比例；服务器因玩家阻挡停下时客户端也停下。
        if (!FMath::IsNearlyEqual(OpenFraction, AuthoritativeFraction))
        {
            OpenFraction = FMath::FInterpConstantTo(OpenFraction, AuthoritativeFraction, DeltaSeconds,
                1.f / FMath::Max(.1f, OpenSeconds));
            ApplyFraction(OpenFraction);
        }
        return;
    }
    const float Target = bOpen ? 1.f : 0.f;
    const float Next = FMath::FInterpConstantTo(OpenFraction, Target, DeltaSeconds, 1.f / FMath::Max(.1f, OpenSeconds));
    if (FMath::IsNearlyEqual(Next, OpenFraction)) return;
    // Check intermediate poses as well so a low frame rate cannot rotate a leaf through the player.
    const float MaxAngle = FMath::Max(FMath::Abs(LeftOpenAngleDegrees), FMath::Abs(RightOpenAngleDegrees));
    const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Next - OpenFraction) * MaxAngle / 2.f));
    const float Before = OpenFraction;
    for (int32 Step = 1; Step <= Steps; ++Step)
    {
        const float Candidate = FMath::Lerp(Before, Next, float(Step) / Steps);
        if (IsBlockedByPawn(Candidate)) break;
        OpenFraction = Candidate;
        ApplyFraction(OpenFraction);
    }
    if (!FMath::IsNearlyEqual(AuthoritativeFraction, OpenFraction))
    {
        AuthoritativeFraction = OpenFraction;
        ForceNetUpdate();
    }
}

FVector ARuinsMapDoor::GetDoorInteractionPoint() const
{
    if (bInitialized && IsValid(LeftLeaf) && IsValid(RightLeaf))
        return (LeftHingeWorld + RightHingeWorld) * .5f + FVector(0.f, 0.f, 90.f);
    return GetActorLocation() + FVector(0.f, 0.f, 90.f);
}

float ARuinsMapDoor::InteractionDistance(const AActor* Player) const
{
    if (!IsValid(Player)) return TNumericLimits<float>::Max();
    return FVector::Dist(GetDoorInteractionPoint(), Player->GetActorLocation());
}

bool ARuinsMapDoor::SetOpen(bool bNewOpen)
{
    if (!HasAuthority() || (bNewOpen && bLocked)) return false;
    bOpen = bNewOpen;
    return true;
}

void ARuinsMapDoor::Unlock() { if (HasAuthority()) bLocked = false; }

bool ARuinsMapDoor::CanInteract_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ASurvivalGameMode>() : nullptr;
    return Player && Player->Health > 0.f && InteractionDistance(Player) <= InteractionRadius &&
        (!Mode || Mode->IsRunning());
}

FString ARuinsMapDoor::GetInteractionText_Implementation(AActor* Interactor)
{
    const auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (bLocked)
        return Player && Player->HasKey(KeyId)
            ? FString(TEXT("E  解锁并开门"))
            : FString(TEXT("已上锁 · 需要钥匙 ")) + KeyId.ToString();
    return bOpen ? FString(TEXT("E  关门")) : FString(TEXT("E  开门"));
}

void ARuinsMapDoor::Interact_Implementation(AActor* Interactor)
{
    auto* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!Player) return;
    // 开门/关门、钥匙校验和距离校验都在原有函数内，接口只负责分发。
    if (!ToggleOpenForPlayer(Player)) Player->NotifyRaidInteraction(TEXT("当前无法开门，请检查钥匙"));
}

float ARuinsMapDoor::GetInteractionRadius_Implementation()
{
    return InteractionRadius;
}

FVector ARuinsMapDoor::GetInteractionLocation_Implementation()
{
    return GetDoorInteractionPoint();
}

bool ARuinsMapDoor::ToggleOpenForPlayer(ARuinsMapCharacter* Player)
{
    if (!HasAuthority() || !IsValid(Player) || Player->Health <= 0.f || InteractionDistance(Player) > InteractionRadius) return false;
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if (Mode && !Mode->IsRunning()) return false;
    if (bLocked)
    {
        if (!Player->HasKey(KeyId)) { Player->NotifyRaidInteraction(TEXT("已上锁 · 需要钥匙 ") + KeyId.ToString()); return false; }
        Unlock();
        Player->NotifyRaidInteraction(TEXT("门锁已开启"));
    }
    return SetOpen(!bOpen);
}
