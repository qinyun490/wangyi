// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/CsCharacter.h"
#include "Game/CsGameModeBase.h"
#include "Characters/CsPlayerCharacter.h"
#include "Player/CsPlayerState.h"
#include "Weapons/Weapon_Base.h"
#include "Engine/World.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Sight.h"
#include "Net/UnrealNetwork.h"


ACsCharacter::ACsCharacter()
{
	UCharacterMovementComponent* CharMoveComp = GetCharacterMovement();
	CharMoveComp->MaxWalkSpeed = 800.0f;
	CharMoveComp->MaxAcceleration = 1000.0f;
	CharMoveComp->GroundFriction = 5.0f;
	CharMoveComp->BrakingDecelerationWalking = 3000.0f;
	CharMoveComp->AirControl = 1.0f;

	PerceptionSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("PerceptionSource"));
	PerceptionSource->RegisterForSense(UAISense_Sight::StaticClass());
}

void ACsCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())  
	{
		if (WeaponClass)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = this;
			CurrentWeapon = GetWorld()->SpawnActor<AWeapon_Base>(WeaponClass, GetActorLocation(), GetActorRotation(), SpawnParams);
		}
		else if (CurrentWeapon)
		{
			CurrentWeapon->SetOwner(this);
		}
	}
}

void ACsCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ACsCharacter::Died()
{
    if (!HasAuthority()) return;
    AController* DeadController = GetController();
    DetachFromControllerPendingDestroy();
    if (ACsGameModeBase* GM = GetWorld()->GetAuthGameMode<ACsGameModeBase>())
    {
        GM->HandleDeath(DeadController, LastAttacker);
    }
    if (IsValid(CurrentWeapon) && CurrentWeapon->GetOwner() == this)
    {
        CurrentWeapon->Destroy();
    }
    Destroy();
}

float ACsCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (!HasAuthority() || Health <= 0.f || DamageAmount <= 0.f) return 0.f;
    const float AppliedDamage = FMath::Clamp(
        Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser), 0.f, Health);
    if (AppliedDamage <= 0.f) return 0.f;
    LastAttacker = EventInstigator;
    Health -= AppliedDamage;
    RefreshHUD();
    ForceNetUpdate();
    if (Health <= 0.f) Died();
    return AppliedDamage;
}
void ACsCharacter::RefreshHUD() {}

void ACsCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACsCharacter, Health);
	DOREPLIFETIME(ACsCharacter, CurrentWeapon);
}

void ACsCharacter::OnRep_Health()
{
	RefreshHUD();
}

void ACsCharacter::OnRep_CurrentWeapon()
{
	RefreshHUD();
}
