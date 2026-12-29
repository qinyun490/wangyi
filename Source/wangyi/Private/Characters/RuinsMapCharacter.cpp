#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/RaidDesign.h"
#include "Gameplay/RuinsBossBeam.h"
#include "EngineUtils.h"
#include "Sound/SoundBase.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsEncumbrance.h"
#include "Abilities/RuinsItemEffects.h"
#include "Quests/RuinsQuests.h"
#include "Game/RuinsMapGameMode.h"
#include "Player/MatchPlayerState.h"
#include "Weapons/Weapon_Base.h"
#include "Engine/World.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Sight.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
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
#include "Quests/CampResident.h"
#include "Characters/ExplorerLocomotion.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Abilities/RuinsUseItemAbility.h"
#include "Gameplay/RuinsRitual.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "UI/RuinsStorageView.h"
#include "Gameplay/RaidLoot.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMeshActor.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/RuinsTacticalMap.h"

ACombatCharacter::ACombatCharacter()
{
    AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
    AbilitySystem->SetIsReplicated(true);
    AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
    Vitals = CreateDefaultSubobject<URuinsAttributes>(TEXT("Vitals"));
	UCharacterMovementComponent* CharMoveComp = GetCharacterMovement();
	CharMoveComp->MaxWalkSpeed = 800.0f;
	CharMoveComp->MaxAcceleration = 1000.0f;
	CharMoveComp->GroundFriction = 5.0f;
	CharMoveComp->BrakingDecelerationWalking = 3000.0f;
	CharMoveComp->AirControl = 1.0f;

	PerceptionSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("PerceptionSource"));
	PerceptionSource->RegisterForSense(UAISense_Sight::StaticClass());
}

void ACombatCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    InitializeVitals();
}
void ACombatCharacter::InitializeVitals()
{
    if (bVitalsInitialized) return;
    bVitalsInitialized = true;
    AbilitySystem->InitAbilityActorInfo(this, this);
    AbilitySystem->AddAttributeSetSubobject(Vitals.Get());
    AbilitySystem->SetNumericAttributeBase(URuinsAttributes::GetMaxHealthAttribute(), MaxHealth);
    AbilitySystem->SetNumericAttributeBase(URuinsAttributes::GetHealthAttribute(), Health);
    Health = Vitals->GetHealth();
    MaxHealth = Vitals->GetMaxHealth();
    if (HasAuthority())
    {
        AbilitySystem->GetGameplayAttributeValueChangeDelegate(URuinsAttributes::GetHealthAttribute()).AddUObject(this, &ACombatCharacter::OnLifeChanged);
        AbilitySystem->GetGameplayAttributeValueChangeDelegate(URuinsAttributes::GetMaxHealthAttribute()).AddUObject(this, &ACombatCharacter::OnMaxLifeChanged);
    }
}

void ACombatCharacter::OnLifeChanged(const FOnAttributeChangeData& Change)
{
    Health = Change.NewValue;
    RefreshHUD();
    ForceNetUpdate();
    if (Change.OldValue > 0.f && Health <= 0.f) Died();
}

void ACombatCharacter::OnMaxLifeChanged(const FOnAttributeChangeData& Change)
{
    MaxHealth = Change.NewValue;
    RefreshHUD();
    ForceNetUpdate();
}

void ACombatCharacter::ChangeHealthCapacity(float MaxDelta, float HealthDelta)
{
    if (!HasAuthority() || Health <= 0.f) return;
    InitializeVitals();
    AbilitySystem->SetNumericAttributeBase(URuinsAttributes::GetMaxHealthAttribute(), MaxHealth + MaxDelta);
    URuinsResourceEffect::Apply(*AbilitySystem, HealthDelta, 0.f);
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
    Destroy();
}

float ACombatCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
    if (const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        if (!Mode->IsRunning()) return 0.f;
    if (!HasAuthority() || Health <= 0.f || DamageAmount <= 0.f) return 0.f;
    InitializeVitals();
    const float AppliedDamage = FMath::Clamp(
        Super::TakeDamage(DamageAmount * Vitals->GetDamageScale(), DamageEvent, EventInstigator, DamageCauser), 0.f, Health);
    if (AppliedDamage <= 0.f) return 0.f;
    LastAttacker = EventInstigator;
    URuinsResourceEffect::Apply(*AbilitySystem, -AppliedDamage, 0.f);
    return AppliedDamage;
}
void ACombatCharacter::RefreshHUD() {}

void ACombatCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACombatCharacter, Health);
    DOREPLIFETIME(ACombatCharacter, MaxHealth);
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
	Encumbrance = CreateDefaultSubobject<URuinsEncumbranceComponent>(TEXT("Encumbrance"));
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
		AddControllerPitchInput(-Input.Y);
	}
}

void AMyCharacter::StartSprint()
{
	if (!bInventoryOpen)
	{
		SetSprinting(true);
	}
}

void AMyCharacter::StopSprint()
{
	SetSprinting(false);
}

void AMyCharacter::SetSprinting(bool bSprint)
{
	if (bWantsToSprint == bSprint) return;
	bWantsToSprint = bSprint;
	if (!HasAuthority()) ServerSetSprinting(bSprint);
}

void AMyCharacter::ServerSetSprinting_Implementation(bool bSprint)
{
	bWantsToSprint = bSprint;
}

void AMyCharacter::OnRep_Sprinting()
{
}

void AMyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AMyCharacter, bWantsToSprint, COND_None);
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
		if (AExtractionChest* Chest = Cast<AExtractionChest>(Nearest)) { IInteractable::Execute_Interact(Chest,this); return; }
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

ARuinsMapCharacter::ARuinsMapCharacter()
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Surface(TEXT("/Game/界面/地图/T_地表测绘.T_地表测绘"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Dungeon(TEXT("/Game/界面/地图/T_地下测绘.T_地下测绘"));
    SurfaceChart=Surface.Object;
    DungeonChart=Dungeon.Object;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    GetCharacterMovement()->MaxStepHeight = 45.f;
    GetCharacterMovement()->JumpZVelocity = 480.f;
    CameraBoom->TargetArmLength = 300.f;
    CameraBoom->SocketOffset = FVector(0.f, 45.f, 55.f);

    UExplorerLocomotion::ConfigureBody(*this, false);
    // 专服没有渲染视口，发射帧也需要更新手骨和枪口的世界坐标。
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Locomotion = CreateDefaultSubobject<UExplorerLocomotion>(TEXT("ExplorerLocomotion"));
    HandWeapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandWeapon"));
    HandWeapon->SetupAttachment(GetMesh(), TEXT("hand_r"));
    HandWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HandWeapon->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Slash(TEXT("/Game/角色/探索者/A_探索者_短剑斜斩"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Shot(TEXT("/Game/角色/探索者/A_探索者_手弩射击"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sword(TEXT("/Game/物品/武器/模型/SM_勘探短剑"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bow(TEXT("/Game/物品/武器/模型/SM_探路手弩"));
    SwordSlash = Slash.Object;
    CrossbowShot = Shot.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Hammer(TEXT("/Game/物品/武器/模型/SM_日轮战锤"));
    HammerModel = Hammer.Object;
    SwordModel = Sword.Object;
    CrossbowModel = Bow.Object;

    // 遗迹交互：与营地一致，从相机视线发一条射线；第三人称相机在角色后方，
    // 因此距离要覆盖相机臂长 + 目标交互半径。
    Interaction = CreateDefaultSubobject<UInteractionComponent>(TEXT("Interaction"));
    Interaction->TraceDistance = 800.f;
}

void ARuinsMapCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        // BaseGame.ini supplies a negative legacy pitch multiplier. Normalize it for these raw mouse bindings.
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        PC->SetDeprecatedInputYawScale(1.f);
        PC->SetDeprecatedInputPitchScale(1.f);
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
    Input->BindAxisKey(EKeys::MouseX, this, &ARuinsMapCharacter::MouseYaw);
    Input->BindAxisKey(EKeys::MouseY, this, &ARuinsMapCharacter::MousePitch);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ARuinsMapCharacter::MapJump);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ARuinsMapCharacter::MapStopJump);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ARuinsMapCharacter::MapInteract);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &ARuinsMapCharacter::GearSkill);
    Input->BindKey(EKeys::F, IE_Pressed, this, &ARuinsMapCharacter::ArmorSkill);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &ARuinsMapCharacter::ToggleStorage);
    Input->BindKey(EKeys::M, IE_Pressed, this, &ARuinsMapCharacter::ToggleTacticalMap);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARuinsMapCharacter::MapFire);
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ARuinsMapCharacter::MapStopFire);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ARuinsMapCharacter::MapReload);
    Input->BindKey(EKeys::Three,IE_Pressed,this,&ARuinsMapCharacter::Bandage);
    Input->BindKey(EKeys::Four,IE_Pressed,this,&ARuinsMapCharacter::FirstAid);
    Input->BindKey(EKeys::Five,IE_Pressed,this,&ARuinsMapCharacter::Tonic);
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARuinsMapCharacter::BuySpeed);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARuinsMapCharacter::BuyHealth);
}

bool ARuinsMapCharacter::CanControl() const
{
    return !IsTacticalMapOpen() && CanExplore();
}

bool ARuinsMapCharacter::CanExplore() const
{
    if (!IsLocallyControlled() || Health <= 0.f) return false;
    // 联机遗迹：服务端尚未把对局状态复制为 Playing 前禁止移动与交互。
    if (GetNetMode() != NM_Standalone && GetWorld()->GetMapName().EndsWith(TEXT("L_遗迹总图")) &&
        !HasNetworkRaidStatus()) return false;
    if (HasNetworkRaidStatus()) return NetworkRaidOutcome == uint8(EExtractionResult::Playing);
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || Mode->Result == EExtractionResult::Waiting;
}

bool ARuinsMapCharacter::CanPerformAuthorityAction() const
{
    // 专服上的远程 Pawn 不是 IsLocallyControlled，不能用本地输入/UI 条件判断服务器行为。
    if (!HasAuthority() || !GetController() || Health <= 0.f) return false;
    if (HasNetworkRaidStatus()) return NetworkRaidOutcome == uint8(EExtractionResult::Playing);
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || (GetNetMode() == NM_Standalone && Mode->Result == EExtractionResult::Waiting);
}

bool ARuinsMapCharacter::CanContinueItemUse() const
{
    if (!HasAuthority())
        return CanControl() && !bInventoryOpen && GetVelocity().SizeSquared() <= 100.f;
    return CanPerformAuthorityAction() && !bServerRaidInventoryOpen
        && (!Locomotion || !Locomotion->IsAttacking())
        && GetVelocity().SizeSquared() <= 100.f;
}

void ARuinsMapCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // 服务器与客户端都用 GAS 的负重倍率设置 CMC 的 MaxWalkSpeed；预测与权威模拟取同一速度。
    if (const URuinsAttributes* Stats = GetVitals())
    {
        const bool bSprint = IsSprinting() && Stats->GetStamina() > 0.f && !bInventoryOpen;
        GetCharacterMovement()->MaxWalkSpeed = (bSprint ? SprintSpeed : WalkSpeed) * Stats->GetMoveSpeedMultiplier();
    }
    if (Locomotion->IsAttacking() && (HasAuthority() ? !CanResolveAttack() : Health <= 0.f))
        Locomotion->StopAttack();
    if (NoticeRemaining > 0.f)
    {
        NoticeRemaining -= DeltaSeconds;
        if (NoticeRemaining <= 0.f) Notice.Empty();
    }
    if (UseAbility.IsValid() && !CanContinueItemUse())
        CancelItemUse();
    if (!CanExplore()) { if(StoragePanel) CloseStorage(); RemoveMapWidgets(); InteractionPrompt.Empty(); if(Interaction) Interaction->SetInteractionEnabled(false); return; }
    LastMapUnderground=IsOnUndergroundMap();
    if (!MinimapPanel) AttachMinimap();
    if (IsTacticalMapOpen()) return;
    if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && IsLocallyControlled())
    {
        if (bInventoryOpen) SetSprinting(false);
        if (!bInventoryOpen && !PC->IsMoveInputIgnored())
        {
            FVector2D Axis(
                (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f),
                (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
            if (Axis.SizeSquared() > 1.f) Axis.Normalize();
            const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
            AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
            AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
            const bool Sprint=PC->IsInputKeyDown(EKeys::LeftShift) && !Axis.IsNearlyZero() && GetVitals()->GetStamina()>0.f;
            SetSprinting(Sprint);
        }
    }
    if(StoragePanel && !SearchedChest.IsExplicitlyNull() && (!SearchedChest.IsValid() || !SearchedChest->CanSearch(this)))CloseStorage();
    // 交互目标与提示由交互组件在客户端检测；打开背包或不可操作时关闭提交入口。
    if (Interaction)
    {
        Interaction->SetInteractionEnabled(!bInventoryOpen && CanControl());
        RefreshInteraction();
    }
}

void ARuinsMapCharacter::MouseYaw(float Value) { if (CanControl() && !bInventoryOpen) AddControllerYawInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MousePitch(float Value) { if (CanControl() && !bInventoryOpen) AddControllerPitchInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MapJump() { if (CanControl() && !bInventoryOpen) Jump(); }
void ARuinsMapCharacter::MapStopJump() { StopJumping(); }
void ARuinsMapCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (HasAuthority() && GetWorld()->IsGameWorld())
    {
        UseAbility = GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(URuinsUseItemAbility::StaticClass()));
        InventoryComponent->OnInventoryChanged.AddDynamic(this, &ARuinsMapCharacter::RefreshArmorEffects);
        RefreshArmorEffects();
        InventoryComponent->OnInventoryChanged.AddDynamic(this, &ARuinsMapCharacter::RefreshHandWeapon);
        RefreshHandWeapon();
    }
}

float ARuinsMapCharacter::GetStaminaFraction() const { return GetVitals()->GetStamina() / FMath::Max(1.f,GetVitals()->GetMaxStamina()); }

void ARuinsMapCharacter::RefreshArmorEffects()
{
    auto* ASC = GetAbilitySystemComponent();
    for (auto It = EquippedEffects.CreateIterator(); It; ++It)
    {
        const int32 Slot = It.Key();
        if (!InventoryComponent->Slots.IsValidIndex(Slot) || InventoryComponent->Slots[Slot].Item.ItemID != It.Value().ItemID)
        {
            ASC->RemoveActiveGameplayEffect(It.Value().Handle);
            It.RemoveCurrent();
        }
    }
    for (int32 Slot = 0; Slot < InventoryComponent->Slots.Num(); ++Slot)
    {
        const auto& Item = InventoryComponent->Slots[Slot].Item;
        if (Item.IsEmpty() || EquippedEffects.Contains(Slot)) continue;
        const auto* Def = InventoryComponent->GetDefinition(Item.ItemID);
        if (!Def || Def->Type != EItemType::Equipment) continue;
        if (Def->DamageTakenScale == 1.f && Def->StaminaRegenBonus == 0.f) continue;
        const auto Handle = URuinsArmorEffect::Equip(*ASC, Def->DamageTakenScale, Def->StaminaRegenBonus);
        if (Handle.IsValid()) EquippedEffects.Add(Slot, {Item.ItemID, Handle});
    }
}

namespace {const URaidGear* GearFor(const UInventoryComponent* Bag,FName ID);}
bool ARuinsMapCharacter::CanUseStack(int32 UID, FInventoryItem& Stack) const
{
    if (!CanPerformAuthorityAction() || bServerRaidInventoryOpen || !InventoryComponent->FindItem(UID, Stack)
        || Stack.Container != EContainerType::Grid || Stack.StackCount < 1) return false;
    const auto* Def = InventoryComponent->GetDefinition(Stack.ItemID);
    if (!Def || (Def->UseSeconds > 0.f && GetVelocity().SizeSquared() > 100.f)) return false;
    if(Def->Recharge>0){
        for(auto& Slot:InventoryComponent->Slots)
            if(Slot.Item.Energy>=0)if(auto* G=GearFor(InventoryComponent,Slot.Item.ItemID);G && Slot.Item.Energy<G->MaxEnergy)return true;
        return false;
    }
    return (Def->HealAmount > 0.f && Health < MaxHealth) || (Def->StaminaAmount > 0.f && GetVitals()->GetStamina() < GetVitals()->GetMaxStamina());
}

void ARuinsMapCharacter::Died()
{
    if (HasAuthority() && HasNetworkRaidStatus())
    {
        CloseRaidContainerAuthority();
        Locomotion->StopAttack();
        CancelItemUse();
        if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
            Mode->HandleDeath(GetController(), nullptr);
        return;
    }
    CloseStorage();
    Super::Died();
}

void ARuinsMapCharacter::ServerUseRaidItem_Implementation(int32 UID)
{
    if (HasNetworkRaidStatus() && !UseInventoryStack(UID))
        ClientRaidInteractionNotice(TEXT("当前无法使用该物品"));
}

bool ARuinsMapCharacter::UseInventoryStack(int32 UID)
{
    if (!HasAuthority() && HasNetworkRaidStatus())
    {
        if (!CanControl()) return false;
        ServerUseRaidItem(UID);
        return true;
    }
    auto* ASC = GetAbilitySystemComponent();
    const auto* Spec = ASC->FindAbilitySpecFromHandle(UseAbility);
    FInventoryItem Stack;
    if (!Spec || Spec->IsActive() || !CanUseStack(UID, Stack)) return false;
    if (bInventoryOpen) CloseStorage();    TGuardValue<int32> Request(RequestedStackUID, UID);
    return ASC->TryActivateAbility(UseAbility);
}

void ARuinsMapCharacter::UseFirstStack(FName ID)
{
    if (!CanControl() || bInventoryOpen) return;
    for (const auto& Item : InventoryComponent->GetGridItems())
    {
        if (Item.ItemID != ID) continue;
        if (!UseInventoryStack(Item.UID)) ShowNotice(TEXT("当前无法使用该物品"));
        return;
    }
    ShowNotice(TEXT("背包中没有该物品"));
}
void ARuinsMapCharacter::CancelItemUse()
{
    auto* ASC = GetAbilitySystemComponent();
    const auto* Spec = ASC->FindAbilitySpecFromHandle(UseAbility);
    if (Spec && Spec->IsActive())
    {
        ASC->CancelAbilityHandle(UseAbility);
        NotifyRaidInteraction(TEXT("使用已中断"));
    }
}

void ARuinsMapCharacter::Bandage(){ UseFirstStack("FieldWrap"); }
void ARuinsMapCharacter::FirstAid(){ UseFirstStack("FieldKit"); }
void ARuinsMapCharacter::Tonic(){ UseFirstStack("FocusTonic"); }
namespace
{
const URaidGear* GearFor(const UInventoryComponent* Bag,FName ID)
{
    if(ID.IsNone())return nullptr;
    const auto* Def=Bag?Bag->GetDefinition(ID):nullptr;
    if(!Def || Def->Gear.IsNull())
        if(auto* Table=GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous())
            Def=Table->FindRow<FItemDefinition>(ID,TEXT("装备表现"),false);
    return Def?Def->Gear.LoadSynchronous():nullptr;
}
ERaidStrike StrikeFor(FName ID,const URaidGear* Gear)
{
    if(Gear && Gear->Strike!=ERaidStrike::Default)return Gear->Strike;
    if(ID=="ScoutBow")return ERaidStrike::Bow;
    if(ID=="SunMaul")return ERaidStrike::Hammer;
    if(ID=="LanternCaster" || (Gear && Gear->Power==EGearPower::Beam))return ERaidStrike::Caster;
    return ERaidStrike::Blade;
}
FName AmmoFor(ERaidStrike Style,const URaidGear* Gear)
{
    if(Gear && !Gear->Ammo.IsNone())return Gear->Ammo;
    return Style==ERaidStrike::Bow?FName("StoneBolt"):FName("GlowRound");
}
}
FName ARuinsMapCharacter::EquippedAttackItem() const
{
    for (const auto& Slot : InventoryComponent->Slots)
    {
        const FName ID = Slot.Item.ItemID;
        if (!ID.IsNone() && Slot.AcceptedType==EItemType::Weapon) return ID;
    }
    return NAME_None;
}

void ARuinsMapCharacter::RefreshHandWeapon()
{
    if (!HasAuthority()) return;
    ++RaidInventoryVersion;
    RaidItems = InventoryComponent->Contents();
    RaidSnapshot.Size={InventoryComponent->GridWidth,InventoryComponent->GridHeight};
    RaidSnapshot.Version = RaidInventoryVersion;
    RaidSnapshot.Items = RaidItems;
    VisibleWeapon = EquippedAttackItem();
    ApplyHeldWeapon(VisibleWeapon);
}

void ARuinsMapCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidSnapshot, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidSafeSnapshot, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidRequestSessionId, COND_OwnerOnly);
    DOREPLIFETIME(ARuinsMapCharacter, VisibleWeapon);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidOutcome, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidPlayerCount, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidSeconds, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkExtraction, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, bNetworkExitAvailable, COND_OwnerOnly);
}

void ARuinsMapCharacter::SetNetworkRaidStatus(float Seconds, float Extraction, bool bExitAvailable, uint8 Outcome)
{
    if (!HasAuthority()) return;
    NetworkRaidSeconds = Seconds;
    NetworkExtraction = Extraction;
    bNetworkExitAvailable = bExitAvailable;
    NetworkRaidOutcome = Outcome;
    // 这里只更新对局状态；请求缓存/会话只在新对局或重连会话切换时重置。
}

void ARuinsMapCharacter::BeginRaidRequestSession(int32 SessionId)
{
    if (!HasAuthority()) return;
    RaidRequestSessionId = FMath::Max(1, SessionId);
    RequestCache.Reset();
    NextTransferRequestId = 1;
    NextDropRequestId = 1;
    LastAppliedTransferRequestId = 0;
    LastAppliedDropRequestId = 0;
    ForceNetUpdate();
}

void ARuinsMapCharacter::OnRep_RequestSession()
{
    // 新会话：客户端本地 RequestId 从头开始，旧会话已处理结果不能复用。
    RequestCache.Reset();
    NextTransferRequestId = 1;
    NextDropRequestId = 1;
    LastAppliedTransferRequestId = 0;
    LastAppliedDropRequestId = 0;
}

FRaidContainerRef ARuinsMapCharacter::MakeRaidContainerRef(UInventoryComponent* Container) const
{
    FRaidContainerRef Ref;
    if (!Container) return Ref;
    if (Container == InventoryComponent) { Ref.Kind = ERaidContainerKind::Self; return Ref; }
    if (Container == RaidSafe) { Ref.Kind = ERaidContainerKind::Safe; return Ref; }
    if (!HasAuthority())
    {
        if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
            Quests && Quests->Safe == Container)
        {
            Ref.Kind = ERaidContainerKind::Safe;
            return Ref;
        }
    }
    if (auto* Chest = Cast<AExtractionChest>(Container->GetOwner());
        Chest && Chest->Loot == Container && SearchedChest.Get() == Chest)
    {
        Ref.Kind = ERaidContainerKind::Chest;
        Ref.Id = FName(*Chest->PointID);
        return Ref;
    }
    if (auto* Ground = Cast<ARaidGroundLoot>(Container->GetOwner());
        Ground && Ground->Items == Container && Ground->Reachable(this))
    {
        Ref.Kind = ERaidContainerKind::Ground;
        Ref.Id = FName(*Ground->PointID);
        return Ref;
    }
    return Ref;
}

void ARuinsMapCharacter::RequestRaidTransfer(const FRaidContainerRef& From, const FRaidContainerRef& To,
    int32 UID, bool bRotated, FIntPoint Cell, int32 Slot)
{
    if (!HasNetworkRaidStatus() || !From.IsValid() || !To.IsValid()) return;
    FRaidItemTransferRequest Request;
    Request.RequestId = NextTransferRequestId++;
    Request.SessionId = RaidRequestSessionId;
    Request.From = From;
    Request.To = To;
    Request.UID = UID;
    Request.bRotated = bRotated;
    Request.Cell = Cell;
    Request.Slot = Slot;
    auto VersionOf = [this](const FRaidContainerRef& Ref) -> int32
    {
        if (Ref.Kind == ERaidContainerKind::Self)
            return HasAuthority() ? RaidInventoryVersion : ClientRaidInventoryVersion;
        if (Ref.Kind == ERaidContainerKind::Safe)
            return HasAuthority() ? RaidSafeSnapshot.Version : RaidSafeSnapshot.Version;
        if (Ref.Kind == ERaidContainerKind::Chest)
        {
            auto* Chest = SearchedChest.Get();
            return Chest && FName(*Chest->PointID) == Ref.Id
                ? (HasAuthority() ? Chest->LootVersion : Chest->SnapshotVersion) : 0;
        }
        if (Ref.Kind == ERaidContainerKind::Ground)
            for (TActorIterator<ARaidGroundLoot> It(GetWorld()); It; ++It)
                if (FName(*It->PointID) == Ref.Id) return HasAuthority() ? It->LootVersion : It->SnapshotVersion;
        return 0;
    };
    Request.FromVersion = VersionOf(From);
    Request.ToVersion = VersionOf(To);
    if (HasAuthority()) ServerTransferItem_Implementation(Request);
    else ServerTransferItem(Request);
}

void ARuinsMapCharacter::RequestRaidDrop(const FRaidContainerRef& From, int32 UID)
{
    if (!HasNetworkRaidStatus() || From.Kind != ERaidContainerKind::Self) return;
    FRaidDropRequest Request;
    Request.RequestId = NextDropRequestId++;
    Request.SessionId = RaidRequestSessionId;
    Request.From = From;
    Request.UID = UID;
    Request.FromVersion = HasAuthority() ? RaidInventoryVersion : ClientRaidInventoryVersion;
    if (HasAuthority()) ServerDropRaidItem_Implementation(Request);
    else ServerDropRaidItem(Request);
}

bool ARuinsMapCharacter::ResolveRaidContainer(const FRaidContainerRef& Ref, UInventoryComponent*& OutInventory,
    int32& OutVersion, AExtractionChest*& OutChest, ARaidGroundLoot*& OutGround, FString& OutError) const
{
    OutInventory = nullptr;
    OutChest = nullptr;
    OutGround = nullptr;
    OutVersion = 0;
    if (Ref.Kind == ERaidContainerKind::Self)
    {
        OutInventory = InventoryComponent;
        OutVersion = RaidInventoryVersion;
        return true;
    }
    if (Ref.Kind == ERaidContainerKind::Safe)
    {
        if (!RaidSafe) { OutError = TEXT("保险箱不可用"); return false; }
        OutInventory = RaidSafe;
        OutVersion = RaidSafeSnapshot.Version;
        return true;
    }
    if (Ref.Kind == ERaidContainerKind::Chest)
    {
        auto* Chest = SearchedChest.Get();
        if (!Chest || !Chest->CanSearch(this) || !Chest->IsObserver(this) || FName(*Chest->PointID) != Ref.Id)
        {
            OutError = TEXT("容器访问已失效");
            return false;
        }
        OutChest = Chest;
        OutInventory = Chest->Loot;
        OutVersion = Chest->LootVersion;
        return true;
    }
    if (Ref.Kind == ERaidContainerKind::Ground)
    {
        for (TActorIterator<ARaidGroundLoot> It(GetWorld()); It; ++It)
        {
            if (FName(*It->PointID) != Ref.Id || !It->Reachable(this)) continue;
            OutGround = *It;
            OutInventory = It->Items;
            OutVersion = It->LootVersion;
            return true;
        }
        OutError = TEXT("地面物品已失效");
        return false;
    }
    OutError = TEXT("非法容器");
    return false;
}

FRaidItemTransferResult ARuinsMapCharacter::BuildTransferResult(const FRaidItemTransferRequest& Request,
    bool bSuccess, const FString& Reason, UInventoryComponent* FromInventory, UInventoryComponent* ToInventory,
    int32 FromVersion, int32 ToVersion, AExtractionChest* Chest, ARaidGroundLoot* Ground) const
{
    FRaidItemTransferResult Result;
    Result.RequestId = Request.RequestId;
    Result.SessionId = Request.SessionId;
    Result.bSuccess = bSuccess;
    Result.Reason = Reason;
    Result.From = Request.From;
    Result.To = Request.To;
    Result.FromVersion = FromVersion;
    Result.ToVersion = ToVersion;
    Result.SelfVersion = RaidInventoryVersion;
    Result.SelfItems = InventoryComponent ? InventoryComponent->Contents() : TArray<FInventoryItem>();
    if (RaidSafe)
    {
        Result.SafeVersion = RaidSafeSnapshot.Version;
        Result.SafeItems = RaidSafe->Contents();
    }
    if (FromInventory) Result.FromItems = FromInventory->GetGridItems();
    if (ToInventory) Result.ToItems = ToInventory->GetGridItems();
    Result.Chest = IsValid(Chest) ? Chest : nullptr;
    Result.Ground = IsValid(Ground) ? Ground : nullptr;
    if (Request.From.Kind == ERaidContainerKind::Self) Result.FromVersion = RaidInventoryVersion;
    else if (Request.From.Kind == ERaidContainerKind::Safe) Result.FromVersion = RaidSafeSnapshot.Version;
    else if (Request.From.Kind == ERaidContainerKind::Chest && Result.Chest) Result.FromVersion = Result.Chest->LootVersion;
    else if (Request.From.Kind == ERaidContainerKind::Ground && Result.Ground) Result.FromVersion = Result.Ground->LootVersion;
    if (Request.To.Kind == ERaidContainerKind::Self) Result.ToVersion = RaidInventoryVersion;
    else if (Request.To.Kind == ERaidContainerKind::Safe) Result.ToVersion = RaidSafeSnapshot.Version;
    else if (Request.To.Kind == ERaidContainerKind::Chest && Result.Chest) Result.ToVersion = Result.Chest->LootVersion;
    else if (Request.To.Kind == ERaidContainerKind::Ground && Result.Ground) Result.ToVersion = Result.Ground->LootVersion;
    return Result;
}

void ARuinsMapCharacter::SendTransferResult(const FRaidItemTransferResult& Result)
{
    // 只缓存真正执行过的请求；失败结果同样保留，重复请求返回同一结果，不再次改资产。
    RequestCache.StoreTransfer(Result);
    ClientRaidTransferResult(Result);
}

void ARuinsMapCharacter::SendDropResult(const FRaidDropResult& Result)
{
    RequestCache.StoreDrop(Result);
    ClientRaidDropResult(Result);
}

void ARuinsMapCharacter::ServerTransferItem_Implementation(FRaidItemTransferRequest Request)
{
    auto Fail = [this, &Request](const FString& Reason)
    {
        UInventoryComponent* FromInventory = nullptr;
        UInventoryComponent* ToInventory = nullptr;
        AExtractionChest* FromChest = nullptr;
        AExtractionChest* ToChest = nullptr;
        ARaidGroundLoot* FromGround = nullptr;
        ARaidGroundLoot* ToGround = nullptr;
        int32 FromVersion = 0, ToVersion = 0;
        FString Ignored;
        ResolveRaidContainer(Request.From, FromInventory, FromVersion, FromChest, FromGround, Ignored);
        ResolveRaidContainer(Request.To, ToInventory, ToVersion, ToChest, ToGround, Ignored);
        const FRaidItemTransferResult Result = BuildTransferResult(Request, false, Reason,
            FromInventory, ToInventory, FromVersion, ToVersion,
            FromChest ? FromChest : ToChest, FromGround ? FromGround : ToGround);
        SendTransferResult(Result);
    };

    if (Request.RequestId <= 0) return;
    if (Request.SessionId != RaidRequestSessionId)
    {
        FRaidItemTransferResult Result = BuildTransferResult(Request, false,
            TEXT("请求会话已失效，请重新操作"), nullptr, nullptr, 0, 0, nullptr, nullptr);
        ClientRaidTransferResult(Result);
        return;
    }
    FRaidItemTransferResult Cached;
    if (RequestCache.FindTransfer(Request.RequestId, Cached))
    {
        ClientRaidTransferResult(Cached);
        return;
    }
    if (Request.RequestId < RequestCache.LastTransferId)
    {
        FRaidItemTransferResult Result = BuildTransferResult(Request, false,
            TEXT("请求已过期，请刷新容器"), nullptr, nullptr, 0, 0, nullptr, nullptr);
        ClientRaidTransferResult(Result);
        return;
    }
    if (!CanPerformAuthorityAction() || !bServerRaidInventoryOpen || (Locomotion && Locomotion->IsAttacking()))
    {
        Fail(TEXT("当前无法操作背包"));
        return;
    }

    UInventoryComponent* Source = nullptr;
    UInventoryComponent* Target = nullptr;
    AExtractionChest* SourceChest = nullptr;
    AExtractionChest* TargetChest = nullptr;
    ARaidGroundLoot* SourceGround = nullptr;
    ARaidGroundLoot* TargetGround = nullptr;
    int32 SourceVersion = 0, TargetVersion = 0;
    FString Error;
    if (!ResolveRaidContainer(Request.From, Source, SourceVersion, SourceChest, SourceGround, Error) ||
        !ResolveRaidContainer(Request.To, Target, TargetVersion, TargetChest, TargetGround, Error))
    {
        Fail(Error.IsEmpty() ? TEXT("容器不可用") : Error);
        return;
    }
    // 不再强制至少一端为背包：合法访问的宝箱/附近物品/保险箱之间均可直接转移。
    if (Request.To.Kind == ERaidContainerKind::Ground)
    {
        Fail(TEXT("不能直接把物品放进地面"));
        return;
    }
    if (Request.From.Kind == Request.To.Kind && Request.From.Id == Request.To.Id &&
        Request.From.Kind == ERaidContainerKind::None)
    {
        Fail(TEXT("非法容器"));
        return;
    }
    if (Request.FromVersion != SourceVersion || Request.ToVersion != TargetVersion)
    {
        Fail(TEXT("容器内容已变化，请刷新后重试"));
        return;
    }
    FInventoryItem Item;
    if (!Source || !Target || !Source->FindItem(Request.UID, Item))
    {
        Fail(TEXT("物品已被移走"));
        return;
    }
    if(Target==RaidSafe)if(auto* D=Source->GetDefinition(Item.ItemID);D && !D->AllowSafe){Fail(TEXT("该物品不能放入保险箱"));return;}
    if (Request.Slot < INDEX_NONE || Request.Slot >= Target->GetSlots().Num()
        || (Request.Slot == INDEX_NONE && (Request.Cell.X < 0 || Request.Cell.Y < 0
            || Request.Cell.X >= Target->GridWidth || Request.Cell.Y >= Target->GridHeight)))
    {
        Fail(TEXT("目标位置无效"));
        return;
    }

    bool bMoved = false;
    if (Source == Target)
    {
        if (Request.Slot != INDEX_NONE && Target->Slots.IsValidIndex(Request.Slot) &&
            !Target->Slots[Request.Slot].Item.IsEmpty())
            bMoved = Target->PlaceItemInSlot(Request.UID, Request.Slot);
        else
            bMoved = Source->MoveDraggedItem(Source, Request.UID,
                Request.bRotated, Request.Cell, Request.Slot);
    }
    else if (Target == InventoryComponent && Request.Slot != INDEX_NONE &&
        Target->Slots.IsValidIndex(Request.Slot) && !Target->Slots[Request.Slot].Item.IsEmpty())
    {
        bMoved = Target->TransferWithSlotSwap(Source, Request.UID, Request.bRotated, Request.Slot);
    }
    else if (Target->CanTransfer(Source, Request.UID, Request.bRotated, Request.Cell, Request.Slot))
    {
        bMoved = Target->Transfer(Source, Request.UID, Request.bRotated, Request.Cell, Request.Slot);
    }
    if (!bMoved)
    {
        Fail(TEXT("目标空间不足或物品状态已变化"));
        return;
    }

    // 等两个容器的最终状态都提交后再更新容器版本并广播给观察者。
    if (SourceChest)
    {
        SourceChest->SyncLoot();
        SourceChest->NotifyObservers();
    }
    if (TargetChest)
    {
        TargetChest->SyncLoot();
        TargetChest->NotifyObservers();
    }
    if (SourceGround && IsValid(SourceGround)) SourceGround->Sync();
    if (Source == InventoryComponent || Target == InventoryComponent) RefreshHandWeapon();
    if (Source == RaidSafe || Target == RaidSafe) RefreshRaidSafeSnapshot();

    FRaidItemTransferResult Result = BuildTransferResult(Request, true, FString(), Source, Target,
        SourceChest ? SourceChest->LootVersion : SourceVersion,
        TargetChest ? TargetChest->LootVersion : TargetVersion,
        SourceChest ? SourceChest : TargetChest, SourceGround);
    SendTransferResult(Result);
}

void ARuinsMapCharacter::ClientRaidTransferResult_Implementation(FRaidItemTransferResult Result)
{
    if (Result.SessionId != RaidRequestSessionId) return;
    if (Result.RequestId > 0)
    {
        if (Result.RequestId <= LastAppliedTransferRequestId) return;
        LastAppliedTransferRequestId = Result.RequestId;
    }
    const bool bNewerSelf = Result.SelfVersion <= 0 || Result.SelfVersion >= ClientRaidInventoryVersion;
    if (bNewerSelf && Result.SelfVersion > 0)
    {
        RaidInventoryVersion = Result.SelfVersion;
        if (Result.From.Kind == ERaidContainerKind::Self || Result.To.Kind == ERaidContainerKind::Self)
            ClientRaidInventoryVersion = Result.SelfVersion;
    }
    if (Result.Chest)
    {
        if (!Result.Chest->Loot->ItemTable)
            Result.Chest->Loot->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        const int32 ChestVersion = Result.From.Kind == ERaidContainerKind::Chest ? Result.FromVersion : Result.ToVersion;
        if (ChestVersion >= Result.Chest->SnapshotVersion)
        {
            if (Result.From.Kind == ERaidContainerKind::Chest) Result.Chest->Loot->LoadContents(Result.FromItems);
            if (Result.To.Kind == ERaidContainerKind::Chest) Result.Chest->Loot->LoadContents(Result.ToItems);
            Result.Chest->LootVersion = ChestVersion;
            Result.Chest->SnapshotVersion = ChestVersion;
        }
    }
    if (Result.Ground && IsValid(Result.Ground))
    {
        if (!Result.Ground->Items->ItemTable)
            Result.Ground->Items->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        const int32 GroundVersion = Result.From.Kind == ERaidContainerKind::Ground ? Result.FromVersion : Result.ToVersion;
        if (GroundVersion >= Result.Ground->SnapshotVersion)
        {
            Result.Ground->Items->LoadContents(Result.From.Kind == ERaidContainerKind::Ground ? Result.FromItems : Result.ToItems);
            Result.Ground->SnapshotVersion = GroundVersion;
        }
    }
    if (bNewerSelf && (Result.From.Kind == ERaidContainerKind::Self || Result.To.Kind == ERaidContainerKind::Self))
        InventoryComponent->LoadContents(Result.SelfItems);
    if (Result.SafeVersion > 0 && Result.SafeVersion >= RaidSafeSnapshot.Version)
    {
        RaidSafeSnapshot.Version = Result.SafeVersion;
        RaidSafeSnapshot.Items = Result.SafeItems;
        OnRep_RaidSafeSnapshot();
    }
    if (!Result.bSuccess && !Result.Reason.IsEmpty()) ShowNotice(Result.Reason);
}

void ARuinsMapCharacter::ServerDropRaidItem_Implementation(FRaidDropRequest Request)
{
    auto FailDrop = [this, &Request](const FString& Reason)
    {
        FRaidDropResult Result;
        Result.RequestId = Request.RequestId;
        Result.SessionId = Request.SessionId;
        Result.bSuccess = false;
        Result.Reason = Reason;
        Result.SelfItems = InventoryComponent->Contents();
        Result.SelfVersion = RaidInventoryVersion;
        SendDropResult(Result);
    };
    if (Request.RequestId <= 0) return;
    if (Request.SessionId != RaidRequestSessionId)
    {
        FRaidDropResult Result;
        Result.RequestId = Request.RequestId;
        Result.SessionId = Request.SessionId;
        Result.bSuccess = false;
        Result.Reason = TEXT("请求会话已失效，请重新操作");
        Result.SelfItems = InventoryComponent->Contents();
        Result.SelfVersion = RaidInventoryVersion;
        ClientRaidDropResult(Result);
        return;
    }
    FRaidDropResult Cached;
    if (RequestCache.FindDrop(Request.RequestId, Cached))
    {
        ClientRaidDropResult(Cached);
        return;
    }
    if (Request.RequestId < RequestCache.LastDropId)
    {
        FRaidDropResult Result;
        Result.RequestId = Request.RequestId;
        Result.SessionId = Request.SessionId;
        Result.bSuccess = false;
        Result.Reason = TEXT("请求已过期，请刷新背包");
        Result.SelfItems = InventoryComponent->Contents();
        Result.SelfVersion = RaidInventoryVersion;
        ClientRaidDropResult(Result);
        return;
    }
    if (!CanPerformAuthorityAction() || !bServerRaidInventoryOpen || (Locomotion && Locomotion->IsAttacking()))
    {
        FailDrop(TEXT("当前无法丢弃物品"));
        return;
    }
    if (Request.From.Kind != ERaidContainerKind::Self || Request.FromVersion != RaidInventoryVersion)
    {
        FailDrop(TEXT("背包内容已变化，请刷新后重试"));
        return;
    }
    if (!DropAtFeet(InventoryComponent, Request.UID))
    {
        FailDrop(TEXT("无法丢弃：地面或物品状态不可用"));
        return;
    }
    FRaidDropResult Result;
    Result.RequestId = Request.RequestId;
    Result.SessionId = Request.SessionId;
    Result.bSuccess = true;
    Result.SelfItems = InventoryComponent->Contents();
    Result.SelfVersion = RaidInventoryVersion;
    SendDropResult(Result);
}

void ARuinsMapCharacter::ClientRaidDropResult_Implementation(FRaidDropResult Result)
{
    if (Result.SessionId != RaidRequestSessionId) return;
    if (Result.RequestId > 0)
    {
        if (Result.RequestId <= LastAppliedDropRequestId) return;
        LastAppliedDropRequestId = Result.RequestId;
    }
    if (Result.SelfVersion <= 0 || Result.SelfVersion >= ClientRaidInventoryVersion)
    {
        if (Result.SelfVersion > 0)
        {
            RaidInventoryVersion = Result.SelfVersion;
            ClientRaidInventoryVersion = Result.SelfVersion;
        }
        InventoryComponent->LoadContents(Result.SelfItems);
    }
    if (!Result.bSuccess && !Result.Reason.IsEmpty()) ShowNotice(Result.Reason);
}

void ARuinsMapCharacter::ServerCloseRaidContainer_Implementation(AExtractionChest* Chest)
{
    CloseRaidContainerAuthority(Chest);
}

void ARuinsMapCharacter::ServerSetRaidInventoryOpen_Implementation(bool bOpen)
{
    SetRaidInventoryOpenAuthority(bOpen);
}

void ARuinsMapCharacter::ClientCloseRaidContainer_Implementation(AExtractionChest* Chest)
{
    if (!Chest || SearchedChest.Get() == Chest) CloseStorageLocal(false);
}

void ARuinsMapCharacter::SetRaidInventoryOpenAuthority(bool bOpen)
{
    if (!HasAuthority()) return;
    bServerRaidInventoryOpen = bOpen;
    if (bOpen && UseAbility.IsValid())
    {
        auto* ASC = GetAbilitySystemComponent();
        const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(UseAbility) : nullptr;
        if (Spec && Spec->IsActive()) CancelItemUse();
    }
}

void ARuinsMapCharacter::CloseRaidContainerAuthority(AExtractionChest* Chest)
{
    AExtractionChest* Target = IsValid(Chest) ? Chest : SearchedChest.Get();
    const bool bCurrent = !IsValid(Target) || SearchedChest.Get() == Target;
    if (IsValid(Target))
    {
        Target->RemoveObserver(this);
        if (SearchedChest.Get() == Target) SearchedChest.Reset();
    }
    // 旧容器被清理时如果玩家已经打开了新容器，不能把新容器的 UI/权限一起关掉。
    if (!bCurrent) return;
    bServerRaidInventoryOpen = false;
    if (IsLocallyControlled()) CloseStorageLocal(false);
    else ClientCloseRaidContainer(Target);
}

void ARuinsMapCharacter::OnRep_RaidSnapshot()
{
    // 版本和物品在同一个复制属性里，避免版本先到而数组还是旧内容。
    if (RaidSnapshot.Version < ClientRaidInventoryVersion) return;
    if (!InventoryComponent->ItemTable)
        InventoryComponent->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    InventoryComponent->GridWidth=RaidSnapshot.Size.X;
    InventoryComponent->GridHeight=RaidSnapshot.Size.Y;
    InventoryComponent->LoadContents(RaidSnapshot.Items);
    RaidInventoryVersion = RaidSnapshot.Version;
    ClientRaidInventoryVersion = RaidSnapshot.Version;
}

void ARuinsMapCharacter::InitializeRaidSafe(const TArray<FInventoryItem>& Items, UDataTable* Table)
{
    if (!HasAuthority()) return;
    RaidSafe = NewObject<UInventoryComponent>(this);
    RaidSafe->GridWidth = 3;
    RaidSafe->GridHeight = 3;
    RaidSafe->Slots.Reset();
    RaidSafe->ItemTable = Table;
    RaidSafe->LoadContents(Items);
    RefreshRaidSafeSnapshot();
}

void ARuinsMapCharacter::RefreshRaidSafeSnapshot()
{
    if (!HasAuthority() || !RaidSafe) return;
    RaidSafeSnapshot.Size={RaidSafe->GridWidth,RaidSafe->GridHeight};
    RaidSafeSnapshot.Version = ++RaidSafeVersion;
    RaidSafeSnapshot.Items = RaidSafe->Contents();
    ForceNetUpdate();
}

void ARuinsMapCharacter::OnRep_RaidSafeSnapshot()
{
    if (RaidSafeSnapshot.Version < RaidSafeVersion) return;
    auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
    if (!Quests) return;
    if (!Quests->Safe) Quests->InitStorage();
    if (!Quests->Safe) return;
    Quests->Safe->GridWidth = RaidSafeSnapshot.Size.X;
    Quests->Safe->GridHeight = RaidSafeSnapshot.Size.Y;
    if (!Quests->Safe->ItemTable)
        Quests->Safe->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    Quests->Safe->LoadContents(RaidSafeSnapshot.Items);
    RaidSafeVersion = RaidSafeSnapshot.Version;
}

void ARuinsMapCharacter::OnRep_VisibleWeapon()
{
    ApplyHeldWeapon(VisibleWeapon);
}

void ARuinsMapCharacter::ApplyHeldWeapon(FName Next)
{
    if (HeldItem == Next) return;
    HeldItem = Next;
    Locomotion->StopAttack();
    HandWeapon->SetStaticMesh(Next == "ScoutBow" ? CrossbowModel.Get()
        : Next == "SurveyBlade" ? SwordModel.Get() : Next == "SunMaul" ? HammerModel.Get() : nullptr);
    if(auto* G=GearFor(InventoryComponent,Next))if(auto* Model=G->Model.LoadSynchronous())HandWeapon->SetStaticMesh(Model);
    GetMesh()->SetMorphTarget(TEXT("ExplorerGrip"), HandWeapon->GetStaticMesh() ? 1.f : 0.f);
    SetWeaponGrip();
}

void ARuinsMapCharacter::SetWeaponGrip()
{
    const auto* Gear=GearFor(InventoryComponent,HeldItem);
    const auto Style=StrikeFor(HeldItem,Gear);
    const bool bBow=Style==ERaidStrike::Bow || Style==ERaidStrike::Caster;
    Locomotion->SetRangedPose(bBow && HandWeapon->GetStaticMesh());
    if (!HandWeapon->GetStaticMesh()) return;
    const auto* Body = GetMesh()->GetSkeletalMeshAsset();
    const FTransform Hand(Body->GetComposedRefPoseMatrix(TEXT("hand_r")));
    // 握拳后的掌心在手腕内侧。固定在参考姿势下，挥动时只跟随右手骨骼。
    const FVector Palm = Hand.GetLocation() + FVector(3.3f, 2.f, -10.5f);
    FQuat Facing = bBow
        ? FQuat(-.8268989, -.0492736, .2202329, .5150804).GetNormalized() * FRotator(0,90,0).Quaternion()
        : FQuat(FVector::UpVector, FMath::DegreesToRadians(12.f)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-124.f));
    // 祭灯铳模型与手弩的本地前轴相反。
    if (Style == ERaidStrike::Caster) Facing = Facing * FQuat(FVector::UpVector, PI);
    const FVector Grip = bBow ? (Style==ERaidStrike::Caster ? FVector(3,0,6) : FVector(-13,0,3.5))
        : FVector(0,0,Style==ERaidStrike::Hammer ? 13.f : 7.8f);
    const FTransform Weapon(Facing, Palm - Facing.RotateVector(Grip));
    HandWeapon->SetRelativeTransform((Gear?Gear->GripOffset:FTransform::Identity)*Weapon.GetRelativeTransform(Hand));
}

void ARuinsMapCharacter::MapFire()
{
    if (!CanControl() || bInventoryOpen || Locomotion->IsAttacking()) return;
    if (HasAuthority()) StartAuthorityAttack();
    else ServerRequestAttack();
}

void ARuinsMapCharacter::ServerRequestAttack_Implementation()
{
    StartAuthorityAttack();
}

bool ARuinsMapCharacter::CanResolveAttack() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return HasAuthority() && GetController() && Health > 0.f && !bInventoryOpen
        && (!HasNetworkRaidStatus() || NetworkRaidOutcome == uint8(EExtractionResult::Playing))
        && (!IsLocallyControlled() || !IsTacticalMapOpen())
        && (!Mode || Mode->IsRunning() || (GetNetMode() == NM_Standalone && Mode->Result == EExtractionResult::Waiting));
}

void ARuinsMapCharacter::MulticastAttackMotion_Implementation(bool bBow, float Rate)
{
    if (!HasAuthority())
        Locomotion->PlayAttack(bBow ? CrossbowShot : SwordSlash, FSimpleDelegate(), {}, Rate);
}

void ARuinsMapCharacter::StartAuthorityAttack()
{
    if (!CanResolveAttack() || bServerRaidInventoryOpen || Locomotion->IsAttacking()) return;
    CancelItemUse();
    const FName ID = EquippedAttackItem();
    if (ID.IsNone()) { ShowNotice(TEXT("请先装备武器")); return; }
    const float Now = GetWorld()->GetTimeSeconds();
    if(Now<ShotReady)return;
    auto* Gear=GearFor(InventoryComponent,ID);
    const auto Style=StrikeFor(ID,Gear);
    const float Interval=Gear?FMath::Clamp(Gear->Interval,0.f,60.f):0.f;
    if (Style==ERaidStrike::Blade || Style==ERaidStrike::Hammer)
    {
        SwingHits.Reset();
        if (Locomotion->PlayAttack(SwordSlash, FSimpleDelegate(),
            TDelegate<void(float, float)>::CreateUObject(this, &ARuinsMapCharacter::SweepMeleeWindow))){
            ShotReady=Now+Interval;
            MulticastAttackMotion(false, 1.f);
        }
        return;
    }
    if(Style==ERaidStrike::Bow || Style==ERaidStrike::Caster)
    {
        const FName Ammo=AmmoFor(Style,Gear);
        if(!InventoryComponent->GetGridItems().ContainsByPredicate([Ammo](const FInventoryItem& Item)
            {return Item.ItemID==Ammo && Item.StackCount>0;})){
            NotifyRaidInteraction(TEXT("背包弹药不足"));return;
        }
        const float Delay = Interval > 0.f ? Interval : (Style == ERaidStrike::Caster ? .55f : .85f);
        const float Rate = Style == ERaidStrike::Caster && CrossbowShot
            ? FMath::Clamp(CrossbowShot->GetPlayLength()/Delay, 1.f, 2.f) : 1.f;
        if(Locomotion->PlayAttack(CrossbowShot,FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::ReleaseAttack,ID), {}, Rate)){
            ShotReady=Now+Delay;
            MulticastAttackMotion(true, Rate);
        }
        return;
    }
    ReleaseAttack(ID);
}

// RaidAttack 在 DefaultEngine.ini 中注册。Pawn 默认忽略 Visibility，
// 单独走攻击通道，避免让其他玩家遮挡拾取、宝箱交互和地面查询。
static ECollisionChannel RaidAttackChannel(const ARuinsMapCharacter& Attacker)
{
    const URaidDesign* Rules = Attacker.HasNetworkRaidStatus() ? URaidDesign::Get() : nullptr;
    return Rules && Rules->EnablePvP ? ECC_GameTraceChannel1 : ECC_Visibility;
}

FVector ARuinsMapCharacter::WeaponMuzzle(bool bBow) const
{
    static const FName Muzzle(TEXT("Muzzle"));
    if (HandWeapon->DoesSocketExist(Muzzle)) return HandWeapon->GetSocketLocation(Muzzle);
    // 原版祭灯铳的枪管沿局部 -X，取枪管前端圆环的圆心，随握持偏移和手骨一起变换。
    const FVector Local = bBow ? FVector(15, 0, 4) : FVector(-15.825, 0, 14.938);
    return HandWeapon->GetComponentTransform().TransformPosition(Local);
}

bool ARuinsMapCharacter::TraceWeaponShot(bool bBow, float Range, FVector& Start, FVector& End, FHitResult& Hit) const
{
    if (!HasAuthority() || !HandWeapon->GetStaticMesh() || Range <= 0.f) return false;
    Start = WeaponMuzzle(bBow);
    FVector Camera = FollowCamera->GetComponentLocation();
    FRotator View = GetBaseAimRotation();
    if (const auto* PC = Cast<APlayerController>(GetController()); PC && PC->IsLocalController())
        PC->GetPlayerViewPoint(Camera, View);

    // 第一条射线只选准心目标，补偿第三人称镜头与枪口的距离。
    const auto Channel = RaidAttackChannel(*this);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsRanged), false, this);
    const FVector Forward = View.Vector();
    const FVector Far = Camera + Forward * (Range + FVector::Dist(Camera, Start));
    FHitResult AimHit;
    const FVector Target = GetWorld()->LineTraceSingleByChannel(AimHit, Camera, Far, Channel, Params)
        ? AimHit.ImpactPoint : Far;
    const FVector Delta = Target - Start;
    if (FVector::DotProduct(Delta, Forward) <= 0.f) return false;

    // 第二条射线从枪口收敛到准心，只有它决定遮挡、实际命中和光束终点。
    End = Start + Delta.GetSafeNormal() * FMath::Min(double(Range), Delta.Size() + 2.0);
    if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Channel, Params))
        End = Hit.ImpactPoint;
    return true;
}

void ARuinsMapCharacter::MulticastCasterShot_Implementation(FVector_NetQuantize10 Start,
    FVector_NetQuantize10 End, FLinearColor Tint, bool bPower, bool bHit)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    // 网络延迟可能使各端手骨处于不同帧。表现从本地枪口出发，命中点使用服务器结果。
    if (!HandWeapon->GetStaticMesh() || StrikeFor(HeldItem, GearFor(InventoryComponent, HeldItem)) != ERaidStrike::Caster)
        return;
    const FVector Origin = WeaponMuzzle(false);
    if (FVector::DotProduct(End - Origin, End - Start) <= 0.) return;
    FActorSpawnParameters Spawn;
    Spawn.Owner = this;
    if (auto* Beam = GetWorld()->SpawnActor<ARuinsBossBeam>(Origin, FRotator::ZeroRotator, Spawn))
        Beam->ShowShot(HandWeapon, End, Tint, bPower, bHit);
}

void ARuinsMapCharacter::ReleaseAttack(FName ID)
{
    if (!CanResolveAttack() || EquippedAttackItem() != ID) return;
    auto* Gear = GearFor(InventoryComponent, ID);
    const auto Style = StrikeFor(ID, Gear);
    if (Style != ERaidStrike::Bow && Style != ERaidStrike::Caster) return;
    const bool bBow = Style == ERaidStrike::Bow;
    FVector Start, End;
    FHitResult Impact;
    if (!TraceWeaponShot(bBow, 6500.f, Start, End, Impact)) return;
    const FLinearColor Tint = Gear ? Gear->Tint : FLinearColor(1.f, .68f, .23f);
    if (!InventoryComponent->ConsumeOne(AmmoFor(Style, Gear)))
    {
        ShowNotice(TEXT("背包弹药不足"));
        return;
    }
    if (!bBow) MulticastCasterShot(Start, End, Tint, false, Impact.bBlockingHit);
    if (Impact.bBlockingHit) ApplyWeaponDamage(Impact.GetActor(), bBow ? 30.f : 45.f);
}

void ARuinsMapCharacter::ApplyWeaponDamage(AActor* Target, float Damage)
{
    if(!HasAuthority() || !IsValid(Target) || Target==this)return;
    const auto* Rules=URaidDesign::Get();
    auto* G=GearFor(InventoryComponent,EquippedAttackItem());
    if(G && !bPowerHit)Damage=G->BaseDamage;
    if(auto* Other=Cast<ARuinsMapCharacter>(Target)){
        if(!Rules || !Rules->EnablePvP || !HasNetworkRaidStatus() || !Other->HasNetworkRaidStatus() || !Other->CanPerformAuthorityAction())return;
        Damage=FMath::Min(Rules->PlayerDamageCap,Damage*(G?G->PvP:.45f));
    }else if(G){
        const auto Path=Target->GetClass()->GetPathName();
        Damage*=Path.Contains(TEXT("首领"))?G->Boss:G->PvE;
    }
    const float Applied = UGameplayStatics::ApplyDamage(Target, Damage, GetController(), this, nullptr);
    if (Applied <= 0.f) return;

    ClientHitFeedback(Applied);
}

void ARuinsMapCharacter::ClientHitFeedback_Implementation(float Applied)
{
    LastHitDamage = Applied;
    HitFeedbackUntil = GetWorld()->GetTimeSeconds() + HitFeedbackDuration;
}

float ARuinsMapCharacter::GetHitFeedback(float& OutDamage) const
{
    OutDamage = LastHitDamage;
    return FMath::Clamp((HitFeedbackUntil - GetWorld()->GetTimeSeconds()) / HitFeedbackDuration, 0.f, 1.f);
}

bool ARuinsMapCharacter::ShowsRangedReticle() const
{
    const FName Weapon = EquippedAttackItem();
    const auto Style=StrikeFor(Weapon,GearFor(InventoryComponent,Weapon));
    return CanControl() && (Style==ERaidStrike::Bow || Style==ERaidStrike::Caster);
}

void ARuinsMapCharacter::SweepMeleeWindow(float From, float To)
{
    if (!CanResolveAttack() || !SwordSlash || !HandWeapon->GetStaticMesh()) return;
    const auto& Skeleton = SwordSlash->GetSkeleton()->GetReferenceSkeleton();
    const int32 HandIndex = Skeleton.FindBoneIndex(TEXT("hand_r"));
    if (HandIndex == INDEX_NONE) return;

    const bool bHammer=StrikeFor(HeldItem,GearFor(InventoryComponent,HeldItem))==ERaidStrike::Hammer;
    const FBox Bounds = HandWeapon->GetStaticMesh()->GetBoundingBox();
    auto WeaponAt = [&](float Time)
    {
        FTransform Hand = FTransform::Identity;
        const FAnimExtractContext Context(static_cast<double>(Time));
        for (int32 Index = HandIndex; Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
        {
            FTransform Local;
            SwordSlash->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), Context, false);
            Hand = Hand * Local;
        }
        return HandWeapon->GetRelativeTransform() * Hand * GetMesh()->GetComponentTransform();
    };

    const ECollisionChannel Channel = RaidAttackChannel(*this);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsMelee), false, this);
    const int32 Steps = FMath::Max(1, FMath::CeilToInt((To-From)*120.f));
    FTransform Previous = WeaponAt(From);
    for (int32 Step = 1; Step <= Steps; ++Step)
    {
        const FTransform Current = WeaponAt(FMath::Lerp(From, To, float(Step)/Steps));
        for (int32 Point = 0; Point <= 4; ++Point)
        {
            const FVector Local(0,0,FMath::Lerp(Bounds.Max.Z*(bHammer ? .75f : .24f), Bounds.Max.Z, Point/4.f));
            const FVector Start = Previous.TransformPosition(Local);
            const FVector End = Current.TransformPosition(Local);
            TArray<FHitResult> Hits;
            GetWorld()->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, Channel,
                FCollisionShape::MakeSphere(bHammer ? 13.f : 6.f), Params);
            for (const FHitResult& Hit : Hits)
            {
                auto* Target = Cast<ACombatCharacter>(Hit.GetActor());
                const TWeakObjectPtr<AActor> Key(Target);
                if (!Target || SwingHits.Contains(Key)) continue;
                SwingHits.Add(Key);
                ApplyWeaponDamage(Target, bHammer ? 65.f : GetDefault<UWeapon_DataAsset>()->Damage);
            }
        }
        Previous = Current;
    }
}
void ARuinsMapCharacter::MapStopFire() { FireReleased(); }
void ARuinsMapCharacter::MapReload()
{
    if (HasNetworkRaidStatus() && (NetworkRaidOutcome == uint8(EExtractionResult::Extracted) ||
        NetworkRaidOutcome == uint8(EExtractionResult::Dead) || NetworkRaidOutcome == uint8(EExtractionResult::TimedOut)))
    {
        const auto* Profile = GetGameInstance()->GetSubsystem<URuinsQuests>();
        if (auto* PC = Cast<APlayerController>(Controller);
            PC && Profile && Profile->State && Profile->State->RaidAccountCredential.IsValid())
            PC->ClientTravel(ACampResident::LobbyTravelURL(Profile->State->RaidAccountCredential), TRAVEL_Absolute);
        else UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry"));

        return;
    }
    if (CanControl()) ReloadPressed();
}
void ARuinsMapCharacter::ToggleStorage()
{
    if(IsTacticalMapOpen())return;
    if(StoragePanel){CloseStorage();return;}
    auto* PC=Cast<APlayerController>(GetController());
    auto* View=GetWorld()->GetGameViewport();
    if(!CanControl() || !PC || !View) return;
    CancelItemUse();
    Locomotion->StopAttack();
    StorageController=PC;
    bInventoryOpen=true;
    TArray<AActor*> CarriedActors;
    GetAttachedActors(CarriedActors,true,true);
    CarriedActors.Add(this);
    for(AActor* Actor:CarriedActors){
        if(IsValid(Actor) && !PC->HiddenActors.Contains(Actor)){
            PC->HiddenActors.Add(Actor);
            HiddenForStorage.Add(Actor);
        }
    }
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::Collapsed);
    FireReleased();StopSprint();StopJumping();ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);
    FStorageView Builder;
    StoragePanel=Builder.Make(GetGameInstance()->GetSubsystem<URuinsQuests>(),InventoryComponent,FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseStorage));
    View->AddViewportWidgetContent(StoragePanel.ToSharedRef(),80);
    FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;OnInventoryOpened();
    if (!HasAuthority()) ServerSetRaidInventoryOpen(true);
    else bServerRaidInventoryOpen=true;
}
void ARuinsMapCharacter::CloseStorage()
{
    CloseStorageLocal(true);
}
void ARuinsMapCharacter::CloseStorageLocal(bool bNotifyServer)
{
    if (bNotifyServer)
    {
        if (HasAuthority())
        {
            if (auto* Chest=SearchedChest.Get()) CloseRaidContainerAuthority(Chest);
            else bServerRaidInventoryOpen=false;
        }
        else
        {
            if (auto* Chest=SearchedChest.Get()) ServerCloseRaidContainer(Chest);
            ServerSetRaidInventoryOpen(false);
        }
    }
    if (SearchedChest.IsValid())
    {
        LastClosedChest = SearchedChest;
        LastClosedChestToken = CurrentChestAccessToken;
    }
    if (StoragePanel)
    {
        if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(StoragePanel.ToSharedRef());
        if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
        if(auto* PC=StorageController.Get())
        {
            for(const auto& Actor:HiddenForStorage)
                if(Actor.IsValid())PC->HiddenActors.Remove(Actor.Get());
            PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);
            PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;
        }
        OnInventoryClosed();
    }
    SearchedChest.Reset();StoragePanel.Reset();bInventoryOpen=false;
    HiddenForStorage.Reset();StorageController.Reset();
}
void ARuinsMapCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority()) CloseRaidContainerAuthority();
    CloseStorageLocal(false);
    RemoveMapWidgets();
    CancelItemUse();
    Super::EndPlay(Reason);
}

void ARuinsMapCharacter::UnPossessed()
{
    if (HasAuthority()) CloseRaidContainerAuthority();
    CloseStorageLocal(false);
    CancelItemUse();
    Locomotion->StopAttack();
    RemoveMapWidgets();
    Super::UnPossessed();
}

void ARuinsMapCharacter::ShowNotice(const FString& Text) { Notice = Text; NoticeRemaining = 3.5f; }
void ARuinsMapCharacter::GrantKey(FName KeyId)
{
    if (!KeyId.IsNone()) { Keys.Add(KeyId); ShowNotice(TEXT("已获得钥匙 · ") + KeyId.ToString()); }
}
bool ARuinsMapCharacter::HasKey(FName KeyId) const
{
    if (KeyId.IsNone()) return false;
    return Keys.Contains(KeyId) || InventoryComponent->GetGridItems().ContainsByPredicate(
        [KeyId](const FInventoryItem& Item)
        {
            return Item.ItemID == KeyId && Item.StackCount > 0;
        });
}

void ARuinsMapCharacter::RefreshInteraction()
{
    InteractionPrompt = Interaction ? Interaction->GetPrompt() : FString();
    if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
        Quests && Quests->NearSite(GetActorLocation()))
        InteractionPrompt = TEXT("E  调查遗迹");
}

void ARuinsMapCharacter::ClientRaidInteractionNotice_Implementation(const FString& NoticeText)
{
    ShowNotice(NoticeText);
}

void ARuinsMapCharacter::NotifyRaidInteraction(const FString& Text)
{
    // 服务器上的提示必须走 Client RPC 才能显示在所属玩家屏幕上；监听服主机直接显示。
    if (HasAuthority()) ClientRaidInteractionNotice(Text);
    else ShowNotice(Text);
}

void ARuinsMapCharacter::ClientOpenRaidContainer_Implementation(AExtractionChest* Chest,
    const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version, int32 AccessToken)
{
    ApplyRaidContainerSnapshot(Chest, Items, GridWidth, GridHeight, Version, AccessToken);
}

void ARuinsMapCharacter::ApplyRaidContainerSnapshot(AExtractionChest* Chest,
    const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version, int32 AccessToken)
{
    if (!IsValid(Chest)) return;
    if (Version < Chest->SnapshotVersion) return;
    CurrentChestAccessToken = AccessToken;
    const bool bAlreadyOpen = StoragePanel.IsValid() && SearchedChest.Get() == Chest;
    if (!bAlreadyOpen && LastClosedChest.Get() == Chest && AccessToken <= LastClosedChestToken) return;
    if (!bAlreadyOpen)
    {
        CloseStorageLocal(false);
        SearchedChest = Chest;
    }
    if (Chest->Loot)
    {
        // 只用于表现层展示箱内物品；权威内容与拾取结果仍以服务器为准。
        if (!Chest->Loot->ItemTable)
            Chest->Loot->ItemTable = InventoryComponent->ItemTable
                ? InventoryComponent->ItemTable
                : GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
        Chest->Loot->GridWidth = FMath::Max(1, GridWidth);
        Chest->Loot->GridHeight = FMath::Max(1, GridHeight);
        Chest->Loot->LoadContents(Items);
    }
    Chest->LootVersion = Version;
    Chest->SnapshotVersion = Version;
    if (!bAlreadyOpen) ToggleStorage();
}

void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;

    // 本地单机：调查地点只需要本地记录；联机由服务器在撤离结算时确认。
    if (!HasNetworkRaidStatus())
    {
        if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
            Quests && Quests->Survey(GetActorLocation()))
        {
            ShowNotice(TEXT("调查已记录 · 请在本局安全撤离"));
            return;
        }
    }

    // 单机与联机共用同一个入口：客户端只提交候选目标，服务器复验后执行接口实现。
    if (Interaction) Interaction->TryInteract();
}

void ARuinsMapCharacter::BuySpeed()
{
    if(!CanControl() || bInventoryOpen)return;
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(true) ? TEXT("移动速度已提升") : TEXT("撤离门开放后可在门边消耗 50 金币升级，每项每局限一次"));
}
void ARuinsMapCharacter::BuyHealth()
{
    if(!CanControl() || bInventoryOpen)return;
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(false) ? TEXT("生命上限已提升") : TEXT("撤离门开放后可在门边消耗 50 金币升级，每项每局限一次"));
}

bool ARuinsMapCharacter::CanUseLoot(UInventoryComponent* Container)const
{
    if(!Container || !bInventoryOpen)return false;
    if(auto* Chest=SearchedChest.Get())return Chest->Loot==Container && Chest->CanSearch(this);
    auto* Ground=Cast<ARaidGroundLoot>(Container->GetOwner());
    return Ground && Ground->Items==Container && Ground->Reachable(this);
}
void ARuinsMapCharacter::PickupGround(ARaidGroundLoot* Ground)
{
    if(!HasAuthority() || !Ground || !CanPerformAuthorityAction() || !Ground->Reachable(this))return;
    auto Contents=Ground->Items->GetGridItems();
    if(Contents.IsEmpty())return;
    int32 TakenTotal=0;
    // 逐摞接收，部分接收后保留剩余；不能因为第一摞取空就清掉后面尚未拾取的物品。
    for(int32 Index=0; Index<Contents.Num();)
    {
        const auto* Def=InventoryComponent->GetDefinition(Contents[Index].ItemID);
        const int32 Count=Def && !Def->Gear.IsNull()?
            (InventoryComponent->AutoTransfer(Ground->Items,Contents[Index].UID)?Contents[Index].StackCount:0):
            InventoryComponent->ReceiveLoot(Contents[Index].ItemID,Contents[Index].StackCount);
        if(Count>0){TakenTotal+=Count;Contents[Index].StackCount-=Count;}
        if(Contents[Index].StackCount<=0)Contents.RemoveAt(Index);
        else ++Index;
    }
    if(!TakenTotal){NotifyRaidInteraction(TEXT("背包空间不足 · Tab 整理"));return;}
    Ground->Items->LoadContents(Contents);
    Ground->Sync();
    NotifyRaidInteraction(FString::Printf(TEXT("已拾取 ×%d"),TakenTotal));
}
bool ARuinsMapCharacter::DropAtFeet(UInventoryComponent* From,int32 UID)
{
    if(!HasAuthority() || !CanPerformAuthorityAction() || !From)return false;
    auto* Q=GetGameInstance()?GetGameInstance()->GetSubsystem<URuinsQuests>():nullptr;
    if(!Q || (From!=InventoryComponent && From!=Q->Safe))return false;
    FInventoryItem Check;
    if(!From->FindItem(UID,Check))return false;
    if(auto* D=From->GetDefinition(Check.ItemID);D && !D->AllowDrop)return false;

    FHitResult Floor;
    if(!GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,230),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DropFloor),false,this)))return false;
    const FTransform T(Floor.ImpactPoint+FVector(0,0,14));
    auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
    if(!Ground)return false;
    Ground->PointID=FGuid::NewGuid().ToString();
    Ground->Items->ItemTable=InventoryComponent->ItemTable;
    Ground->Items->GridWidth=Ground->Items->GridHeight=FMath::Max(InventoryComponent->GridWidth,InventoryComponent->GridHeight);
    Ground->AppearanceChance=0;
    auto* State=GetWorld()->GetSubsystem<URaidLootState>();
    auto& Record=State->Records.FindOrAdd(Ground->PointID);

    // 先移除来源，再完成掉落物；任何一步失败都回滚，避免“背包还在 + 地面也有”。
    const auto Before=From->Contents();
    FInventoryItem Dropped=From->DropItem(UID);
    if(Dropped.IsEmpty() || Dropped.UID!=UID)
    {
        From->LoadContents(Before);
        Ground->Destroy();
        State->Records.Remove(Ground->PointID);
        return false;
    }
    if(From==Q->Safe && !Q->SaveStorage())
    {
        From->LoadContents(Before);
        Ground->Destroy();
        State->Records.Remove(Ground->PointID);
        return false;
    }
    Dropped.GridX=Dropped.GridY=0;Dropped.Container=EContainerType::Grid;Dropped.SlotIndex=INDEX_NONE;
    Record.Items={Dropped};Record.Searched=true;
    Ground->FinishSpawning(T);
    for(TActorIterator<ARuinsCoreAltar> It(GetWorld());It;++It)
        if(It->OfferDropped(this,Ground))break;
    return true;
}

void ARuinsMapCharacter::AttachMinimap()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* Local=PC?PC->GetLocalPlayer():nullptr;
    if(!Local || !Local->ViewportClient || MinimapPanel)return;

    ChartOwner=Local;
    MinimapPanel=SNew(SRuinsTacticalMap)
        .Player(this).SurfaceMap(SurfaceChart.Get()).UndergroundMap(DungeonChart.Get())
        .Expanded(false).Visibility(bInventoryOpen?EVisibility::Collapsed:EVisibility::HitTestInvisible);
    Local->ViewportClient->AddViewportWidgetForPlayer(Local,MinimapPanel.ToSharedRef(),5);
}

bool ARuinsMapCharacter::IsMinimapVisible() const
{
    return MinimapPanel && MinimapPanel->GetVisibility().IsVisible();
}

bool ARuinsMapCharacter::IsOnUndergroundMap() const
{
    const double FeetZ=GetActorLocation().Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return RuinsMapProjection::IsUnderground(FeetZ,LastMapUnderground);
}

void ARuinsMapCharacter::ToggleTacticalMap()
{
    if(TacticalMapPanel)
    {
        CloseTacticalMap();
        return;
    }
    if(!CanControl())return;
    AttachMinimap();
    auto* Local=ChartOwner.Get();
    auto* PC=Cast<APlayerController>(GetController());
    if(!Local || !Local->ViewportClient || !PC)return;
    if(StoragePanel)CloseStorage();

    ChartController=PC;
    bCursorBeforeMap=PC->bShowMouseCursor;
    CancelItemUse();
    FireReleased();
    StopSprint();
    StopJumping();
    ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);
    TacticalMapPanel=SNew(SRuinsTacticalMap)
        .Player(this).SurfaceMap(SurfaceChart.Get()).UndergroundMap(DungeonChart.Get()).Expanded(true)
        .OnDismiss(FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseTacticalMap));
    MinimapPanel->SetVisibility(EVisibility::Collapsed);
    Local->ViewportClient->AddViewportWidgetForPlayer(Local,TacticalMapPanel.ToSharedRef(),75);
    FInputModeUIOnly Input;
    Input.SetWidgetToFocus(TacticalMapPanel);
    PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;
}

void ARuinsMapCharacter::CloseTacticalMap()
{
    if(!TacticalMapPanel)return;
    if(auto* Local=ChartOwner.Get(); Local && Local->ViewportClient)
        Local->ViewportClient->RemoveViewportWidgetForPlayer(Local,TacticalMapPanel.ToSharedRef());
    TacticalMapPanel.Reset();
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    if(auto* PC=ChartController.Get())
    {
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor=bCursorBeforeMap;
    }
    ChartController.Reset();
}

void ARuinsMapCharacter::RemoveMapWidgets()
{
    CloseTacticalMap();
    if(MinimapPanel)
    {
        if(auto* Local=ChartOwner.Get(); Local && Local->ViewportClient)
            Local->ViewportClient->RemoveViewportWidgetForPlayer(Local,MinimapPanel.ToSharedRef());
        MinimapPanel.Reset();
    }
    ChartOwner.Reset();
}

void ARuinsMapCharacter::ApplyTraining(const TArray<FName>& Marks)
{
 if(!HasAuthority() || bTrained)return;
 bTrained=true;
 URaidDesign::Capacity(Marks,InventoryComponent,RaidSafe);
 auto Value=[&](FName Id,float Max){return FMath::Clamp(URaidDesign::Bonus(Marks,Id),0.f,Max);};
 SearchBonus=Value("Search",100);HealBonus=Value("Heal",100);CarryBonus=Value("Carry",30);
 ChangeHealthCapacity(Value("Life",30),Value("Life",30));
 auto* ASC=GetAbilitySystemComponent();
 const float Cap=100+Value("Stamina",80);
 ASC->SetNumericAttributeBase(URuinsAttributes::GetMaxStaminaAttribute(),Cap);
 ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaAttribute(),Cap);
 ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaRegenAttribute(),10+Value("Regen",10));
 InventoryComponent->OnInventoryChanged.Broadcast();
 RefreshRaidSafeSnapshot();
}
bool ARuinsMapCharacter::ChargeGear(int32 Amount)
{
 for(auto& Slot:InventoryComponent->Slots){
  auto& I=Slot.Item;
  if(I.IsEmpty() || I.Energy<0)continue;
  auto* D=InventoryComponent->GetDefinition(I.ItemID);
  auto* G=D?D->Gear.LoadSynchronous():nullptr;
  if(!G || I.Energy>=G->MaxEnergy)continue;
  if(Amount>0){
   I.Energy=FMath::Min<int64>(G->MaxEnergy,int64(I.Energy)+Amount);
   RefreshHandWeapon();
  }
  return true;
 }
 return false;
}
void ARuinsMapCharacter::GearSkill(){if(CanControl()&&!bInventoryOpen)ServerGearSkill(false);}
void ARuinsMapCharacter::ArmorSkill(){if(CanControl()&&!bInventoryOpen)ServerGearSkill(true);}
URuinsPowerAbility::URuinsPowerAbility(){
 InstancingPolicy=EGameplayAbilityInstancingPolicy::InstancedPerExecution;
 NetExecutionPolicy=EGameplayAbilityNetExecutionPolicy::ServerOnly;
}
void URuinsPowerAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
 const FGameplayAbilityActivationInfo Activation,const FGameplayEventData* Event){
 auto* Player=Cast<ARuinsMapCharacter>(Info->AvatarActor.Get());
 bool Ok=Player && Player->ExecuteGearSkill(GetAbilityLevel()==2);
 EndAbility(Handle,Info,Activation,true,!Ok);
}
void ARuinsMapCharacter::ServerGearSkill_Implementation(bool Armor)
{
 if(!CanResolveAttack() || bServerRaidInventoryOpen || Locomotion->IsAttacking() || !CanPerformAuthorityAction())return;
 FGameplayAbilitySpec Spec(URuinsPowerAbility::StaticClass(),Armor?2:1);
 GetAbilitySystemComponent()->GiveAbilityAndActivateOnce(Spec);
}
bool ARuinsMapCharacter::ExecuteGearSkill(bool Armor, bool bBeamRelease)
{
 if(!CanResolveAttack())return false;
 float& Ready=Armor?ArmorReady:GearReady;
 const float Now=GetWorld()->GetTimeSeconds();
 if(Now<Ready){NotifyRaidInteraction(TEXT("装备冷却中"));return false;}
 for(auto& Slot:InventoryComponent->Slots){
  auto& I=Slot.Item;
  if(I.IsEmpty() || (Armor?Slot.SlotName!="Armor":I.ItemID!=EquippedAttackItem()))continue;
  const auto* Def=InventoryComponent->GetDefinition(I.ItemID);
  auto* G=Def?Def->Gear.LoadSynchronous():nullptr;
  if(!G || G->MaxEnergy<=0 || G->Cost<=0 || G->Magnitude<0 || G->Range<=0)break;
  int32 Energy=I.Energy<0?G->MaxEnergy:FMath::Min(I.Energy,G->MaxEnergy);
  int32 Life=I.Durability<0?G->Life:I.Durability;
  if(Energy<G->Cost || Life<=0){NotifyRaidInteraction(TEXT("能量或耐久不足，请充能或维护"));return false;}
  auto* Custom=G->Ability.LoadSynchronous();
  if(!G->Ability.IsNull() && (!Custom || !GetAbilitySystemComponent()))
  {
   NotifyRaidInteraction(TEXT("装备技能不可用"));
   return false;
  }
  // 贯光沿用射击动作。出光时复验持有物与角色状态，再扣除能量和耐久。
  if(!Armor && !Custom && G->Power==EGearPower::Beam && !bBeamRelease)
  {
   const FName WeaponId = I.ItemID;
   const FGuid Instance = I.InstanceId;
   auto Fire = FSimpleDelegate::CreateWeakLambda(this, [this, WeaponId, Instance]()
   {
       if (!CanResolveAttack() || bServerRaidInventoryOpen || EquippedAttackItem() != WeaponId) return;
       for (const auto& Current : InventoryComponent->Slots)
           if (Current.Item.ItemID == WeaponId && Current.Item.InstanceId == Instance)
           {
               ExecuteGearSkill(false, true);
               return;
           }
   });
   if (!Locomotion->PlayAttack(CrossbowShot, MoveTemp(Fire), {}, 1.f)) return false;
   MulticastAttackMotion(true, 1.f);
   return true;
  }
  FVector ShotStart, ShotEnd;
  FHitResult ShotHit;
  if(!Custom && G->Power==EGearPower::Beam && !TraceWeaponShot(false,G->Range,ShotStart,ShotEnd,ShotHit))
      return false;
  if(!Custom && G->Power==EGearPower::Restore && Health>=MaxHealth)return false;
  CancelItemUse();
  const float PreviousReady=Ready;
  Ready=Now+FMath::Max(1.f,G->Cooldown);
  if(!I.InstanceId.IsValid())I.InstanceId=FGuid::NewGuid();
  const FGuid UsedId=I.InstanceId;
  const int32 OldEnergy=I.Energy, OldLife=I.Durability;
  I.Energy=Energy-G->Cost;I.Durability=Life-1;
  if(Custom)
  {
   FGameplayAbilitySpec Spec(Custom);
   if(!GetAbilitySystemComponent()->GiveAbilityAndActivateOnce(Spec).IsValid())
   {
    Ready=PreviousReady;
    for(auto& Current:InventoryComponent->Slots)
    {
     if(Current.Item.InstanceId!=UsedId)continue;
     Current.Item.Energy=OldEnergy;
     Current.Item.Durability=OldLife;
     break;
    }
    RefreshHandWeapon();
    NotifyRaidInteraction(TEXT("装备技能未能发动"));
    return false;
   }
  }
  NotifyRaidInteraction(FString::Printf(TEXT("能量 %d/%d · 耐久 %d"),Energy-G->Cost,G->MaxEnergy,Life-1));
  RefreshHandWeapon();
  if(auto* Sound=G->Sound.LoadSynchronous())UGameplayStatics::PlaySoundAtLocation(this,Sound,GetActorLocation());
  if(Custom)return true;
  TGuardValue<bool> Power(bPowerHit,true);
  FVector Eye;FRotator Aim;GetActorEyesViewPoint(Eye,Aim);
  FCollisionQueryParams Params(SCENE_QUERY_STAT(GearSkill),false,this);
  if(G->Power==EGearPower::Restore)URuinsResourceEffect::Apply(*GetAbilitySystemComponent(),G->Magnitude,0);
  else if(G->Power==EGearPower::Beam){
   MulticastCasterShot(ShotStart, ShotEnd, G->Tint, true, ShotHit.bBlockingHit);
   if(ShotHit.bBlockingHit) ApplyWeaponDamage(ShotHit.GetActor(),G->Magnitude);
  }else{
   for(TActorIterator<ACombatCharacter> It(GetWorld());It;++It){
    if(*It==this || GetDistanceTo(*It)>G->Range)continue;
    FHitResult Hit;
    if(!GetWorld()->LineTraceSingleByChannel(Hit,Eye,It->GetActorLocation(),ECC_Visibility,Params)||Hit.GetActor()==*It)
        ApplyWeaponDamage(*It,G->Magnitude);
   }
  }
  return true;
 }
 NotifyRaidInteraction(TEXT("未装备对应主动技能"));return false;
}
