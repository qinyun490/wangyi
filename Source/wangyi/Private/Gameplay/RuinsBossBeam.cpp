#include "Gameplay/RuinsBossBeam.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"

ARuinsBossBeam::ARuinsBossBeam()
{
    bReplicates = true;
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(TEXT("/Game/怪物/特效/M_遗迹辉光"));
    auto MakePart = [&](FName Name, UStaticMesh* Mesh)
    {
        auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(RootComponent);
        Part->SetStaticMesh(Mesh);
        Part->SetMaterial(0, Light.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        return Part;
    };
    Core = MakePart(TEXT("Core"), Tube.Object);
    Halo = MakePart(TEXT("Halo"), Tube.Object);
    SourceFlare = MakePart(TEXT("SourceFlare"), Sphere.Object);
    ImpactFlare = MakePart(TEXT("ImpactFlare"), Sphere.Object);
}

void ARuinsBossBeam::ApplyAim(FVector Direction, float Range, float Radius, FLinearColor Tint)
{
    Axis = Direction.GetSafeNormal();
    Reach = FMath::Max(1.f, Range);
    BeamRadius = FMath::Max(1.f, Radius);
    auto Paint = [](UStaticMeshComponent* Part, FLinearColor Color)
    {
        if (auto* Material = Part->CreateAndSetMaterialInstanceDynamic(0))
            Material->SetVectorParameterValue(TEXT("BeamColor"), Color);
    };
    Paint(Core, (Tint * .4f + FLinearColor::White * .6f) * 5.f);
    Paint(Halo, Tint * .85f);
    Paint(SourceFlare, Tint * 3.f);
    Paint(ImpactFlare, Tint * 2.2f);
    UpdateBeam(nullptr, 0, 0);
}

void ARuinsBossBeam::Aim(FVector Direction, float Range, float Radius, FLinearColor Tint)
{
    ApplyAim(Direction, Range, Radius, Tint);
    if (HasAuthority()) MulticastAim(Direction, Range, Radius, Tint);
}

void ARuinsBossBeam::MulticastAim_Implementation(FVector Direction, float Range, float Radius, FLinearColor Tint)
{
    if (!HasAuthority()) ApplyAim(Direction, Range, Radius, Tint);
}

void ARuinsBossBeam::Pulse(float Duration)
{
    bFired = true;
    bHitThisPulse = false;
    PulseLength = PulseTime = FMath::Max(.04f, Duration);
    if (HasAuthority()) MulticastPulse(Duration);
}

void ARuinsBossBeam::MulticastPulse_Implementation(float Duration)
{
    if (!HasAuthority())
    {
        bFired = true;
        bHitThisPulse = false;
        PulseLength = PulseTime = FMath::Max(.04f, Duration);
    }
}

void ARuinsBossBeam::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) UpdateBeam(nullptr, 0.f, DeltaSeconds);
}

void ARuinsBossBeam::UpdateBeam(ACombatCharacter* Target, float Damage, float DeltaSeconds)
{
    Age += DeltaSeconds;
    const FVector Start = GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsBossBeam), false, GetOwner());
    Query.AddIgnoredActor(this);
    FHitResult Hit;
    const bool Obstructed = GetWorld()->SweepSingleByChannel(Hit, Start, Start + Axis * Reach,
        FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(BeamRadius), Query);
    const float Length = Obstructed ? FMath::Clamp(float(FVector::DotProduct(Hit.ImpactPoint - Start, Axis)), 0.f, Reach) : Reach;
    const bool Firing = PulseTime > 0.f;
    if (Firing && !bHitThisPulse && Target && Hit.GetActor() == Target)
    {
        bHitThisPulse = true;
        UGameplayStatics::ApplyDamage(Target, Damage, GetInstigatorController(), this, nullptr);
    }
    const float Envelope = Firing ? FMath::Clamp(PulseTime / PulseLength * 3.f, .05f, 1.f) : 0.f;
    const float Radius = Firing ? BeamRadius * Envelope : 1.1f + .25f * FMath::Sin(Age * 16.f);
    const bool Visible = Firing || !bFired;
    const FRotator Rotation = FRotationMatrix::MakeFromZ(Axis).Rotator();
    auto DrawTube = [&](UStaticMeshComponent* Part, float Width)
    {
        Part->SetVisibility(Visible && Length > 1.f);
        Part->SetWorldLocationAndRotation(Start + Axis * (Length * .5f), Rotation);
        Part->SetWorldScale3D(FVector(Width / 50.f, Width / 50.f, Length / 100.f));
    };
    DrawTube(Core, Radius * .45f);
    DrawTube(Halo, Radius);
    SourceFlare->SetVisibility(Visible);
    SourceFlare->SetWorldScale3D(FVector((Firing ? Radius * 1.7f : 3.f + FMath::Min(Age * 6.f, 7.f)) / 50.f));
    ImpactFlare->SetVisibility(Visible && Obstructed);
    ImpactFlare->SetWorldLocation(Start + Axis * Length);
    ImpactFlare->SetWorldScale3D(FVector((Firing ? Radius * 2.f : 2.5f) / 50.f));
    PulseTime = FMath::Max(0.f, PulseTime - DeltaSeconds);
}
