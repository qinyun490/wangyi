// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/CsPlayerCharacter.h"
#include "Player/CsPlayerController.h"
#include "Player/CsPlayerState.h"
#include "UI/CsUserWidget.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_DataAsset.h"
#include "EnhancedInputComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"

ACsPlayerCharacter::ACsPlayerCharacter()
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

void ACsPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ACsPlayerCharacter::Move);
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &ACsPlayerCharacter::Look);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Triggered, this, &ACsPlayerCharacter::FireStart);
		EnhancedInput->BindAction(FireAction, ETriggerEvent::Completed, this, &ACsPlayerCharacter::FireEnd);
		EnhancedInput->BindAction(ReloadAction, ETriggerEvent::Started, this, &ACsPlayerCharacter::Reload);
	}
}

void ACsPlayerCharacter::RefreshHUD()
{
	ACsPlayerController* PC = nullptr;
	if (ACsPlayerState* PS = GetPlayerState<ACsPlayerState>())
	{
		PC = Cast<ACsPlayerController>(PS->GetPlayerController());
	}
	if (!PC) return;

	UCsUserWidget* HUD = PC->GetHUDWidget();
	if (!HUD) return;
	
	HUD->UpdateHealth(Health, MaxHealth);

	if (CurrentWeapon && CurrentWeapon->WeaponData)
	{
		HUD->UpdateAmmo(CurrentWeapon->GetCurrentAmmo(), CurrentWeapon->GetMagazineSize());
	}
	
	if (ACsPlayerState* PS = GetPlayerState<ACsPlayerState>())
	{
		HUD->UpdateKills(PS->Kills);
		HUD->UpdateDeath(PS->Death);
	}
}

void ACsPlayerCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D MovementVector = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), MovementVector.Y);
	AddMovementInput(GetActorRightVector(), MovementVector.X);
}

void ACsPlayerCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D LookAxisVector = Value.Get<FVector2D>();
	AddControllerPitchInput(LookAxisVector.Y);
	AddControllerYawInput(LookAxisVector.X);
}

void ACsPlayerCharacter::FireStart(const FInputActionValue& Value)
{
	if (!CurrentWeapon) return;
	
	if (CurrentWeapon->WeaponData)
	{
		AddControllerPitchInput(CurrentWeapon->WeaponData->Recoil);
	}
	ServerFire(FirstPersonCamera->GetComponentLocation(), FirstPersonCamera->GetForwardVector());
}

void ACsPlayerCharacter::FireEnd(const FInputActionValue& Value)
{
	ServerStopFire();
}

void ACsPlayerCharacter::Reload(const FInputActionValue& Value)
{
	if (CurrentWeapon) ServerReload();
}

void ACsPlayerCharacter::ServerFire_Implementation(FVector StartLocation, FVector AimDirection)
{
	if (CurrentWeapon)
	{
		CurrentWeapon->Fire(StartLocation, AimDirection);
	}
}

void ACsPlayerCharacter::ServerStopFire_Implementation()
{
	if (CurrentWeapon) CurrentWeapon->StopFire();
}

void ACsPlayerCharacter::ServerReload_Implementation()
{
	if (CurrentWeapon) CurrentWeapon->Reload();
}
