#include "MyCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Math/RotationMatrix.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "EngineUtils.h"
#include "Weapons/Weapon_Base.h"
#include "Systems/MJGameConfigData.h"

AMyCharacter::AMyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// 第三人称：角色不随相机旋转，移动时转身朝向移动方向
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 540.f, 0.f);
	if (GameConfigData)
	{
		Movement->MaxWalkSpeed = GameConfigData->WalkSpeed;
		WalkSpeed = GameConfigData->WalkSpeed;
		SprintSpeed = GameConfigData->SprintSpeed;
	}
	else
	{
		Movement->MaxWalkSpeed = 600.f;
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 300.f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));
}

void AMyCharacter::BeginPlay()
{
	Super::BeginPlay();

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	// 如果没有配置 InputMappingContext，自动创建并绑定默认按键
	if (!InventoryMappingContext)
	{
		InventoryMappingContext = NewObject<UInputMappingContext>(this, TEXT("DefaultInputMappingContext"));
		if (InventoryMappingContext)
		{
			// 确保所有 InputAction 都已创建
			if (!MoveAction) MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
			if (!LookAction) LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
			if (!JumpAction) JumpAction = NewObject<UInputAction>(this, TEXT("IA_Jump"));
			if (!SprintAction) SprintAction = NewObject<UInputAction>(this, TEXT("IA_Sprint"));
			if (!FireAction) FireAction = NewObject<UInputAction>(this, TEXT("IA_Fire"));
			if (!AimAction) AimAction = NewObject<UInputAction>(this, TEXT("IA_Aim"));
			if (!ReloadAction) ReloadAction = NewObject<UInputAction>(this, TEXT("IA_Reload"));
			if (!InteractAction) InteractAction = NewObject<UInputAction>(this, TEXT("IA_Interact"));
			if (!ToggleInventoryAction) ToggleInventoryAction = NewObject<UInputAction>(this, TEXT("IA_ToggleInventory"));

			// 绑定默认按键
			InventoryMappingContext->MapAction(MoveAction, ETriggerEvent::Triggered, EKeys::W);
			InventoryMappingContext->MapAction(MoveAction, ETriggerEvent::Triggered, EKeys::S);
			InventoryMappingContext->MapAction(MoveAction, ETriggerEvent::Triggered, EKeys::A);
			InventoryMappingContext->MapAction(MoveAction, ETriggerEvent::Triggered, EKeys::D);
			InventoryMappingContext->MapAction(LookAction, ETriggerEvent::Triggered, EKeys::MouseX);
			InventoryMappingContext->MapAction(LookAction, ETriggerEvent::Triggered, EKeys::MouseY);
			InventoryMappingContext->MapAction(JumpAction, ETriggerEvent::Triggered, EKeys::SpaceBar);
			InventoryMappingContext->MapAction(SprintAction, ETriggerEvent::Triggered, EKeys::LeftShift);
			InventoryMappingContext->MapAction(FireAction, ETriggerEvent::Triggered, EKeys::LeftMouseButton);
			InventoryMappingContext->MapAction(AimAction, ETriggerEvent::Triggered, EKeys::RightMouseButton);
			InventoryMappingContext->MapAction(ReloadAction, ETriggerEvent::Triggered, EKeys::R);
			InventoryMappingContext->MapAction(InteractAction, ETriggerEvent::Triggered, EKeys::E);
			InventoryMappingContext->MapAction(ToggleInventoryAction, ETriggerEvent::Triggered, EKeys::Tab);
		}
	}

	// 注册映射上下文
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				if (InventoryMappingContext)
				{
					Subsystem->AddMappingContext(InventoryMappingContext, 0);
				}
			}
		}
	}
}

void AMyCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (MoveAction)
		{
			EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AMyCharacter::Move);
		}
		if (LookAction)
		{
			EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &AMyCharacter::Look);
		}
		if (JumpAction)
		{
			EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
			EIC->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
		}
		if (SprintAction)
		{
			EIC->BindAction(SprintAction, ETriggerEvent::Started, this, &AMyCharacter::StartSprint);
			EIC->BindAction(SprintAction, ETriggerEvent::Completed, this, &AMyCharacter::StopSprint);
		}
		if (FireAction)
		{
			EIC->BindAction(FireAction, ETriggerEvent::Triggered, this, &AMyCharacter::FirePressed);
			EIC->BindAction(FireAction, ETriggerEvent::Completed, this, &AMyCharacter::FireReleased);
			EIC->BindAction(FireAction, ETriggerEvent::Canceled, this, &AMyCharacter::FireReleased);
		}
		if (AimAction)
		{
			EIC->BindAction(AimAction, ETriggerEvent::Started, this, &AMyCharacter::AimPressed);
			EIC->BindAction(AimAction, ETriggerEvent::Completed, this, &AMyCharacter::AimReleased);
		}
		if (ReloadAction)
		{
			EIC->BindAction(ReloadAction, ETriggerEvent::Started, this, &AMyCharacter::ReloadPressed);
		}
		if (InteractAction)
		{
			EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &AMyCharacter::InteractPressed);
		}
		if (ToggleInventoryAction)
		{
			EIC->BindAction(ToggleInventoryAction, ETriggerEvent::Started, this, &AMyCharacter::ToggleInventoryPressed);
		}
	}
}

// ==== 输入回调 ====

void AMyCharacter::Move(const FInputActionValue& Value)
{
	if (bInventoryOpen)
	{
		return;
	}
	const FVector2D Input = Value.Get<FVector2D>();
	if (Controller)
	{
		// 把 WASD 从相机空间转到世界空间
		const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
		const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
		AddMovementInput(Forward, Input.Y);
		AddMovementInput(Right, Input.X);
	}
}

void AMyCharacter::Look(const FInputActionValue& Value)
{
	if (bInventoryOpen)
	{
		return;
	}
	const FVector2D Input = Value.Get<FVector2D>();
	if (Controller)
	{
		AddControllerYawInput(Input.X);
		AddControllerPitchInput(Input.Y);
	}
}

void AMyCharacter::StartSprint()
{
	if (!bInventoryOpen)
	{
		GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
	}
}

void AMyCharacter::StopSprint()
{
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AMyCharacter::FirePressed()
{
	if (!bInventoryOpen)
	{
		if (HasAuthority() && IsValid(CurrentWeapon)) CurrentWeapon->Fire(FollowCamera->GetComponentLocation(), FollowCamera->GetForwardVector());
		OnFire();
	}
}

void AMyCharacter::FireReleased()
{
	if (IsValid(CurrentWeapon)) CurrentWeapon->StopFire();
}

void AMyCharacter::AimPressed()
{
	if (!bInventoryOpen)
	{
		OnAimStart();
	}
}

void AMyCharacter::AimReleased()
{
	OnAimEnd();
}

void AMyCharacter::ReloadPressed()
{
	if (!bInventoryOpen)
	{
		if (HasAuthority() && IsValid(CurrentWeapon)) CurrentWeapon->Reload();
		OnReload();
	}
}

void AMyCharacter::InteractPressed()
{
	if (!bInventoryOpen)
	{
		AActor* Nearest = nullptr;
		float BestDistance = 200.f;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->IsA<AExtractionChest>() && !It->IsA<AExtractionGold>()) continue;
			const float Distance = GetDistanceTo(*It);
			if (Distance <= BestDistance) { BestDistance = Distance; Nearest = *It; }
		}
		if (AExtractionChest* Chest = Cast<AExtractionChest>(Nearest)) { Chest->Open(this); return; }
		if (AExtractionGold* GoldPickup = Cast<AExtractionGold>(Nearest)) { GoldPickup->Collect(this); return; }
		OnInteract();
	}
}

void AMyCharacter::ToggleInventoryPressed()
{
	bInventoryOpen = !bInventoryOpen;
	if (bInventoryOpen)
	{
		FireReleased();
		StopSprint();
		OnInventoryOpened();
	}
	else
	{
		OnInventoryClosed();
	}
}
