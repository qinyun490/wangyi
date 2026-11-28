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

void UExplorerLocomotion::UpdatePose(float Delta)
{
    ACharacter* Owner = CastChecked<ACharacter>(GetOwner());
    auto* Mesh = Owner->GetMesh();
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
                const bool bRun = Speed > (Current == Run ? 620.f : 650.f);
                Next = bRun ? Run : Walk;
                Rate = FMath::Clamp(Speed / (bRun ? 720.f : 360.f), .55f, 1.7f);
            }
        }
    }
    bWasAirborne = bAirborne;
    if (Next && Current != Next)
    {
        Mesh->PlayAnimation(Next, bLoop);
        Current = Next;
    }
    if (Current) Mesh->SetPlayRate(Rate);
}
