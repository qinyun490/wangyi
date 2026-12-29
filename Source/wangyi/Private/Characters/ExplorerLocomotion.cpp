#include "Characters/ExplorerLocomotion.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

UExplorerLocomotion::UExplorerLocomotion()
{
    PrimaryComponentTick.bCanEverTick = true;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAsset(TEXT("/Game/角色/探索者/A_探索者_待机"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkAsset(TEXT("/Game/角色/探索者/A_探索者_行走"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAsset(TEXT("/Game/角色/探索者/A_探索者_奔跑"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> RiseAsset(TEXT("/Game/角色/探索者/A_探索者_起跳"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> FallAsset(TEXT("/Game/角色/探索者/A_探索者_下落"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> LandAsset(TEXT("/Game/角色/探索者/A_探索者_落地"));
    Idle = IdleAsset.Object;
    Walk = WalkAsset.Object;
    Run = RunAsset.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> ReadyIdle(TEXT("/Game/角色/探索者/A_探索者_远程待机"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> ReadyWalk(TEXT("/Game/角色/探索者/A_探索者_远程行走"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> ReadyRun(TEXT("/Game/角色/探索者/A_探索者_远程奔跑"));
    RangedIdle = ReadyIdle.Object;
    RangedWalk = ReadyWalk.Object;
    RangedRun = ReadyRun.Object;
    Rise = RiseAsset.Object;
    Fall = FallAsset.Object;
    Land = LandAsset.Object;
}

void UExplorerLocomotion::ConfigureBody(ACharacter& Character, bool bFirstPerson)
{
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/角色/探索者/SK_探索者"));
    auto* Mesh = Character.GetMesh();
    Mesh->SetSkeletalMesh(Body.Object);
    Mesh->SetRelativeLocation(FVector(0, 0, -Character.GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
    // Imported feet point along +Y. Character movement faces +X.
    Mesh->SetRelativeRotation(FRotator(0, -90, 0));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetOwnerNoSee(bFirstPerson);
    Mesh->bCastHiddenShadow = bFirstPerson;
}

void UExplorerLocomotion::BeginPlay()
{
    Super::BeginPlay();
    ACharacter* Owner = CastChecked<ACharacter>(GetOwner());
    AddTickPrerequisiteComponent(Owner->GetCharacterMovement());
    Owner->GetMesh()->AddTickPrerequisiteComponent(this);
    UpdatePose(0.f);
}

void UExplorerLocomotion::TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Delta, Tick, TickFunction);
    UpdatePose(Delta);
}

bool UExplorerLocomotion::PlayAttack(UAnimSequence* Sequence, FSimpleDelegate OnImpact,
    TDelegate<void(float, float)> OnWindow, float Rate)
{
    if (!Sequence || Attack) return false;
    const auto* Release = Sequence->AuthoredSyncMarkers.FindByPredicate(
        [](const FAnimSyncMarker& Marker) { return Marker.MarkerName == TEXT("Release"); });
    if (!ensureMsgf(Release, TEXT("%s requires a Release sync marker"), *Sequence->GetName())) return false;
    auto* Owner = CastChecked<ACharacter>(GetOwner());
    bOrientBeforeAttack = Owner->GetCharacterMovement()->bOrientRotationToMovement;
    Owner->GetCharacterMovement()->bOrientRotationToMovement = false;
    if (Owner->HasAuthority()) Owner->SetActorRotation(FRotator(0, Owner->GetControlRotation().Yaw, 0));
    Attack = Sequence;
    Impact = MoveTemp(OnImpact);
    AttackWindow = MoveTemp(OnWindow);
    WindowStart = FMath::Max(0.f, Release->Time - 2.f/30.f);
    WindowEnd = FMath::Min(Sequence->GetPlayLength(), Release->Time + 3.f/30.f);
    for (const FAnimSyncMarker& Marker : Sequence->AuthoredSyncMarkers)
    {
        if (Marker.MarkerName == TEXT("AttackStart")) WindowStart = Marker.Time;
        if (Marker.MarkerName == TEXT("AttackEnd")) WindowEnd = Marker.Time;
    }
    AttackTime = 0.f;
    ReleaseTime = Release->Time;
    Current = nullptr;
    Owner->GetMesh()->PlayAnimation(Sequence, false);
    AttackRate = FMath::Clamp(Rate, 1.f, 2.f);
    Owner->GetMesh()->SetPlayRate(AttackRate);
    return true;
}

void UExplorerLocomotion::SetRangedPose(bool bEnabled)
{
    if (bRangedPose == bEnabled) return;
    bRangedPose = bEnabled;
    if (HasBegunPlay() && !Attack) UpdatePose(0.f);
}

void UExplorerLocomotion::StopAttack()
{
    if (!Attack) return;
    Attack = nullptr;
    Impact.Unbind();
    AttackWindow.Unbind();
    CastChecked<ACharacter>(GetOwner())->GetCharacterMovement()->bOrientRotationToMovement = bOrientBeforeAttack;
    UpdatePose(0.f);
}

void UExplorerLocomotion::UpdatePose(float Delta)
{
    ACharacter* Owner = CastChecked<ACharacter>(GetOwner());
    auto* Mesh = Owner->GetMesh();
    if (Attack)
    {
        if (Owner->HasAuthority()) Owner->SetActorRotation(FRotator(0, Owner->GetControlRotation().Yaw, 0));
        const float PreviousTime = AttackTime;
        AttackTime += Delta * AttackRate;
        const float From = FMath::Max(PreviousTime, WindowStart);
        const float To = FMath::Min(AttackTime, WindowEnd);
        if (To > From && AttackWindow.IsBound())
        {
            const auto Callback = AttackWindow;
            Callback.Execute(From, To);
        }
        if (AttackTime >= ReleaseTime && Impact.IsBound())
        {
            FSimpleDelegate Fire = MoveTemp(Impact);
            Impact.Unbind();
            Fire.ExecuteIfBound();
        }
        if (!Attack || AttackTime < Attack->GetPlayLength()) return;
        StopAttack();
        return;
    }
    const FVector Velocity = Owner->GetVelocity();
    const float Speed = Velocity.Size2D();
    const bool bAirborne = Owner->GetCharacterMovement()->IsFalling();
    UAnimSequence* Next = Idle;
    bool bLoop = false;
    float Rate = 1.f;
    if (bAirborne)
    {
        LandingRemaining = 0.f;
        Next = Velocity.Z > 0.f ? Rise : Fall;
    }
    else
    {
        if (bWasAirborne && Land)
        {
            LandingRemaining = Land->GetPlayLength();
        }
        if (LandingRemaining > 0.f)
        {
            LandingRemaining -= Delta;
            Next = Land;
        }
        else
        {
            bLoop = true;
            if (Speed > 5.f)
            {
                const bool bRun = Speed > ((Current == Run || Current == RangedRun) ? 620.f : 650.f);
                Next = bRun ? Run : Walk;
                Rate = FMath::Clamp(Speed / (bRun ? 720.f : 360.f), .55f, 1.7f);
            }
        }
    }
    if (bRangedPose && bLoop)
    {
        if (Next == Idle && RangedIdle) Next = RangedIdle;
        else if (Next == Walk && RangedWalk) Next = RangedWalk;
        else if (Next == Run && RangedRun) Next = RangedRun;
    }
    bWasAirborne = bAirborne;
    if (Next && Current != Next)
    {
        Mesh->PlayAnimation(Next, bLoop);
        Current = Next;
    }
    if (Current) Mesh->SetPlayRate(Rate);
}
