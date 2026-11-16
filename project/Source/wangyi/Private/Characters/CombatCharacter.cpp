// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/CombatCharacter.h"
#include "Game/MatchGameMode.h"
#include "Characters/CombatPlayerCharacter.h"
#include "Player/MatchPlayerState.h"
#include "Weapons/Weapon_Base.h"
#include "Engine/World.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Sight.h"
#include "Net/UnrealNetwork.h"
#include "Game/SurvivalGameMode.h"


ACombatCharacter::ACombatCharacter()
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

void ACombatCharacter::BeginPlay()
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

void ACombatCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void ACombatCharacter::Died()
{
    if (!HasAuthority()) return;
    AController* DeadController = GetController();
    if (AMatchGameMode* GM = GetWorld()->GetAuthGameMode<AMatchGameMode>())
    {
        GM->HandleDeath(DeadController, LastAttacker);
    }
    DetachFromControllerPendingDestroy();
    if (IsValid(CurrentWeapon) && CurrentWeapon->GetOwner() == this)
    {
        CurrentWeapon->Destroy();
    }
    FinishDeath();
}

void ACombatCharacter::FinishDeath()
{
    // 默认收尾就是立即销毁；派生类（如 AEnemyCharacter）覆盖成"等死亡动画播完再销毁"
    Destroy();
}

float ACombatCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        if (!Mode->IsRunning()) return 0.f;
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
void ACombatCharacter::RefreshHUD() {}

void ACombatCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACombatCharacter, Health);
	DOREPLIFETIME(ACombatCharacter, CurrentWeapon);
}

void ACombatCharacter::OnRep_Health()
{
	RefreshHUD();
}

void ACombatCharacter::OnRep_CurrentWeapon()
{
	RefreshHUD();
}
