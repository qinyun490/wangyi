// 系统: A 玩家控制与 B 搜集入口
// 职责: 绑定玩家输入，并把交互、背包和局内收益作为组件组合。
// 信号: 通过组件事件向 UI 广播，角色自身保留输入蓝图钩子。
// 方法: 实现移动、视角、交互和背包开关输入。
// 依赖: EnhancedInput、UInventoryComponent、UInteractionComponent、URunLootComponent。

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
#include "Inventory/RunLootComponent.h"
#include "Inventory/ShopComponent.h"
#include "Interaction/InteractionComponent.h"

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
	Movement->MaxWalkSpeed = WalkSpeed;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 300.f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));
	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
	RunLootComponent = CreateDefaultSubobject<URunLootComponent>(TEXT("RunLootComponent"));
	ShopComponent = CreateDefaultSubobject<UShopComponent>(TEXT("ShopComponent"));
}

void AMyCharacter::BeginPlay()
{
	Super::BeginPlay();

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	// 注册映射上下文（首次进入时）
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			UEnhancedInputLocalPlayerSubsystem* Subsystem =
				ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer);
			if (Subsystem)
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
			EIC->BindAction(FireAction, ETriggerEvent::Started, this, &AMyCharacter::FirePressed);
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
			EIC->BindAction(
				ToggleInventoryAction,
				ETriggerEvent::Started,
				this,
				&AMyCharacter::ToggleInventoryPressed);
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
		OnFire();
	}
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
		OnReload();
	}
}

void AMyCharacter::InteractPressed()
{
	if (!bInventoryOpen && InteractionComponent)
	{
		// 接口交互优先；找不到接口目标时保留旧蓝图钩子做兼容。
		if (!InteractionComponent->TryInteract())
		{
			OnInteract();
		}
	}
}

void AMyCharacter::ToggleInventoryPressed()
{
	bInventoryOpen = !bInventoryOpen;
	if (bInventoryOpen)
	{
		OnInventoryOpened();
	}
	else
	{
		OnInventoryClosed();
	}
}
