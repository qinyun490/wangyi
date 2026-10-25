// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/CombatPlayerCharacter.h"
#include "Player/MatchPlayerController.h"
#include "Player/MatchPlayerState.h"
#include "UI/PlayerHUDWidget.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_DataAsset.h"
#include "EnhancedInputComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"

ACombatPlayerCharacter::ACombatPlayerCharacter()
{
	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 64.0f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	bUseControllerRotationYaw = true;

	FirstPersonArms = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArms"));
	FirstPersonArms->SetupAttachment(FirstPersonCamera);
	FirstPersonArms->SetRelativeLocation(FVector(30.0f, 0.0f, -30.0f));
	FirstPersonArms->bOnlyOwnerSee = true;
}

void ACombatPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ACombatPlayerCharacter::Move);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ACombatPlayerCharacter::Look);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Triggered, this, &ACombatPlayerCharacter::FireStart);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ACombatPlayerCharacter::FireEnd);
		EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Started, this, &ACombatPlayerCharacter::Reload);
	}
}

void ACombatPlayerCharacter::RefreshHUD()
{
	AMatchPlayerController* PC = nullptr;
	if (AMatchPlayerState* PS = GetPlayerState<AMatchPlayerState>())
	{
		PC = Cast<AMatchPlayerController>(PS->GetPlayerController());
	}
	if (!PC) return;

	UPlayerHUDWidget* HUD = PC->GetHUDWidget();
	if (!HUD) return;
	
	HUD->UpdateHealth(Health, MaxHealth);

	if (CurrentWeapon && CurrentWeapon->WeaponData)
	{
		HUD->UpdateAmmo(CurrentWeapon->GetCurrentAmmo(), CurrentWeapon->GetMagazineSize());
	}
	
	if (AMatchPlayerState* PS = GetPlayerState<AMatchPlayerState>())
	{
		HUD->UpdateKills(PS->Kills);
		HUD->UpdateDeath(PS->Death);
	}
}

void ACombatPlayerCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), MovementVector.Y);
	AddMovementInput(GetActorRightVector(), MovementVector.X);
}

void ACombatPlayerCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();
	AddControllerPitchInput(LookAxisVector.Y);
	AddControllerYawInput(LookAxisVector.X);
}

void ACombatPlayerCharacter::FireStart(const FInputActionValue& Value)
{
	if (!CurrentWeapon) return;
	
	if (CurrentWeapon->WeaponData)
	{
		AddControllerPitchInput(CurrentWeapon->WeaponData->Recoil);
	}
	ServerFire(FirstPersonCamera->GetComponentLocation(), FirstPersonCamera->GetForwardVector());
}

void ACombatPlayerCharacter::FireEnd(const FInputActionValue& Value)
{
	ServerStopFire();
}

void ACombatPlayerCharacter::Reload(const FInputActionValue& Value)
{
	if (CurrentWeapon) ServerReload();
}

void ACombatPlayerCharacter::ServerFire_Implementation(FVector StartLocation, FVector AimDirection)
{
	if (CurrentWeapon)
	{
		CurrentWeapon->Fire(StartLocation, AimDirection);
	}
}

void ACombatPlayerCharacter::ServerStopFire_Implementation()
{
	if (CurrentWeapon) CurrentWeapon->StopFire();
}

void ACombatPlayerCharacter::ServerReload_Implementation()
{
	if (CurrentWeapon) CurrentWeapon->Reload();
}
