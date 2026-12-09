#include "MyCharacter.h"

#include "GameFramework/SpringArmComponent.h"
#include "Abilities/RuinsEncumbrance.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Math/RotationMatrix.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedActionKeyMapping.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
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
	Movement->MaxWalkSpeed = WalkSpeed;

	// 弹簧臂必须在这里创建：AMyCharacter 及其子类（ARuinsMapCharacter）都会直接用它，
	// 之前漏了 CreateDefaultSubobject，导致 CameraBoom 是空指针、构造即崩溃。
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 300.f;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bDoCollisionTest = true;

	// 配置资产是软指针，构造函数阶段还没加载，数值统一放到 BeginPlay 里覆盖。

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	InventoryComponent = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComponent"));

	// 负重组件（自 main 并入）：把背包总重写进 GAS 的 CarriedWeight，再由倍率影响移速/体力消耗。
	Encumbrance = CreateDefaultSubobject<URuinsEncumbranceComponent>(TEXT("Encumbrance"));
}

void AMyCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 配置资产在这里才安全加载：构造函数里 LoadSynchronous 拿不到、直接解引用会崩。
	if (UMJGameConfigData* Config = GameConfigData.LoadSynchronous())
	{
		WalkSpeed = Config->WalkSpeed;
		SprintSpeed = Config->SprintSpeed;
		if (CameraBoom)
		{
			CameraBoom->TargetArmLength = Config->WalkSpeed * 0.5f;
		}
	}

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	// 缓存"非瞄准"档的相机基准值：退出瞄准要还原回去。
	// 取在配置覆盖之后，基准就是最终真正生效的那一档（不是构造函数里的临时值）。
	if (CameraBoom)
	{
		DefaultArmLength = CameraBoom->TargetArmLength;
	}
	if (FollowCamera)
	{
		DefaultFOV = FollowCamera->FieldOfView;
	}

	// 如果没有配置 InputMappingContext，自动创建并绑定默认按键
	if (bUseEnhancedInput && !InventoryMappingContext)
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

			// 动作类型必须写对：Move/Look 是 Axis2D，其余是布尔。
			// 新建的 UInputAction 默认是 Boolean，不设的话 Move/Look 取不到 FVector2D。
			MoveAction->ValueType = EInputActionValueType::Axis2D;
			LookAction->ValueType = EInputActionValueType::Axis2D;
			JumpAction->ValueType = EInputActionValueType::Boolean;
			SprintAction->ValueType = EInputActionValueType::Boolean;
			FireAction->ValueType = EInputActionValueType::Boolean;
			AimAction->ValueType = EInputActionValueType::Boolean;
			ReloadAction->ValueType = EInputActionValueType::Boolean;
			InteractAction->ValueType = EInputActionValueType::Boolean;
			ToggleInventoryAction->ValueType = EInputActionValueType::Boolean;

			// 把 1D 按键搬进 Axis2D 的对应分量：
			//   W/S 要走 Y 分量（前后），靠 Swizzle(YXZ) 把 X 换到 Y；
			//   S/A 要取负，靠 Negate。
			// 不加修饰器的话，四个键会全挤在 X 分量上互相抵消，WASD 等于失效。
			auto MapMoveKey = [this](const FKey& Key, bool bNegate, bool bToYAxis)
			{
				FEnhancedActionKeyMapping& Mapping = InventoryMappingContext->MapKey(MoveAction, Key);
				if (bNegate)
				{
					Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InventoryMappingContext));
				}
				if (bToYAxis)
				{
					UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(InventoryMappingContext);
					Swizzle->Order = EInputAxisSwizzle::YXZ;
					Mapping.Modifiers.Add(Swizzle);
				}
			};

			MapMoveKey(EKeys::W, false, true);   // 前 → +Y
			MapMoveKey(EKeys::S, true,  true);   // 后 → -Y
			MapMoveKey(EKeys::A, true,  false);  // 左 → -X
			MapMoveKey(EKeys::D, false, false);  // 右 → +X

			// 鼠标用 Mouse2D（Mouse XY 2D-Axis）：X 给偏航、Y 给俯仰。
			// 引擎的 MouseY 已经是"上滑为正"，所以这里不要再加 Negate，否则又变成反转。
			InventoryMappingContext->MapKey(LookAction, EKeys::Mouse2D);

			InventoryMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
			InventoryMappingContext->MapKey(SprintAction, EKeys::LeftShift);
			InventoryMappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
			InventoryMappingContext->MapKey(AimAction, EKeys::RightMouseButton);
			InventoryMappingContext->MapKey(ReloadAction, EKeys::R);
			InventoryMappingContext->MapKey(InteractAction, EKeys::E);
			InventoryMappingContext->MapKey(ToggleInventoryAction, EKeys::Tab);
		}
	}

	// 注册映射上下文（关掉 Enhanced Input 时整段跳过，避免与原生按键双驱动）
	if (bUseEnhancedInput)
	{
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
}

void AMyCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 关掉 Enhanced Input 时直接返回：子类（ARuinsMapCharacter）用原生按键接管全部操作，
	// 两边都绑会让同一个动作被触发两次。
	if (!bUseEnhancedInput)
	{
		return;
	}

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

// ==== 瞄准（ADS）====
// Tick（瞄准期间的自动退出）、CanAim、SetAiming、ApplyAimCamera 拆在 MyCharacter_Aim.cpp：
// 它们整体只服务"瞄准"一件事，而且宿主文件加上那段会超过 §4.10 的 400 行上限（闸门会 FAIL）。
// 仓库里 InventoryComponent_Ops.cpp / InventoryComponent_Grid.cpp 是同样的做法（§3.2 宿主名 + 下划线 + 模块名）。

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
		bWantsToSprint = true;
		GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
	}
}

void AMyCharacter::StopSprint()
{
	bWantsToSprint = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AMyCharacter::SetSprinting(bool bSprint)
{
	if (bSprint) { StartSprint(); }
	else { StopSprint(); }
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
	// 只有"手持远程武器"才进瞄准；背包开着 / 已死 / 手里是近战或投掷物都会被 CanAim 挡掉。
	// 原来这里只调 OnAimStart()（蓝图钩子），C++ 里没有任何瞄准状态——相机因此从来不动。
	SetAiming(true);
}

void AMyCharacter::AimReleased()
{
	// 松开右键无条件退出，避免卡在瞄准姿态里
	SetAiming(false);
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
		// 背包打开 → 退出瞄准（05 §7 状态冲突表：背包打开时移动/射击/跳跃一律禁止）
		SetAiming(false);
		FireReleased();
		StopSprint();
		OnInventoryOpened();
	}
	else
	{
		OnInventoryClosed();
	}
}
