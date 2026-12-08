#include "Characters/RuinsMapCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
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
    if (HasNetworkRaidStatus()) return NetworkRaidOutcome == uint8(EExtractionResult::Playing);
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || Mode->Result == EExtractionResult::Waiting;
}

void ARuinsMapCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Locomotion->IsAttacking() && (HasAuthority() ? !CanResolveAttack() : Health <= 0.f))
        Locomotion->StopAttack();
    if (NoticeRemaining > 0.f)
    {
        NoticeRemaining -= DeltaSeconds;
        if (NoticeRemaining <= 0.f) Notice.Empty();
    }
    if (UseAbility.IsValid() && (!CanControl() || bInventoryOpen || GetVelocity().SizeSquared() > 100.f))
        CancelItemUse();
    if (!CanExplore()) { if(StoragePanel) CloseStorage(); RemoveMapWidgets(); InteractionPrompt.Empty(); return; }
    LastMapUnderground=IsOnUndergroundMap();
    if (!MinimapPanel) AttachMinimap();
    if (IsTacticalMapOpen()) return;
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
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
            const float Rate = Sprint ? -14.f : (PC->IsInputKeyDown(EKeys::LeftShift) ? 0.f : GetVitals()->GetStaminaRegen());
            const float Current = GetVitals()->GetStamina();
            if (HasAuthority() && ((Rate < 0.f && Current > 0.f) || (Rate > 0.f && Current < 100.f)))
                GetAbilitySystemComponent()->ApplyModToAttribute(URuinsAttributes::GetStaminaAttribute(), EGameplayModOp::Additive, Rate * DeltaSeconds);
            GetCharacterMovement()->MaxWalkSpeed=Sprint?SprintSpeed:WalkSpeed;
        }
    }
    if(StoragePanel && !SearchedChest.IsExplicitlyNull() && (!SearchedChest.IsValid() || !SearchedChest->CanSearch(this)))CloseStorage();
    InteractionRefresh -= DeltaSeconds;
    if (InteractionRefresh <= 0.f)
    {
        RefreshInteraction();
        InteractionRefresh = .12f;
    }
}

void ARuinsMapCharacter::MouseYaw(float Value) { if (CanControl() && !bInventoryOpen) AddControllerYawInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MousePitch(float Value) { if (CanControl() && !bInventoryOpen) AddControllerPitchInput(-Value * MouseSensitivity); }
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

float ARuinsMapCharacter::GetStaminaFraction() const { return GetVitals()->GetStamina() / 100.f; }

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

bool ARuinsMapCharacter::CanUseStack(int32 UID, FInventoryItem& Stack) const
{
    if (!CanResolveAttack() || !InventoryComponent->FindItem(UID, Stack)
        || Stack.Container != EContainerType::Grid || Stack.StackCount < 1) return false;
    const auto* Def = InventoryComponent->GetDefinition(Stack.ItemID);
    if (!Def || (Def->UseSeconds > 0.f && GetVelocity().SizeSquared() > 100.f)) return false;
    return (Def->HealAmount > 0.f && Health < MaxHealth) || (Def->StaminaAmount > 0.f && GetVitals()->GetStamina() < 100.f);
}

void ARuinsMapCharacter::Died()
{
    if (HasAuthority() && HasNetworkRaidStatus())
    {
        Locomotion->StopAttack();
        CancelItemUse();
        if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
            Mode->HandleDeath(GetController(), nullptr);
        return;
    }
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
    if (bInventoryOpen) CloseStorage();
    TGuardValue<int32> Request(RequestedStackUID, UID);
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
        ShowNotice(TEXT("使用已中断"));
    }
}

void ARuinsMapCharacter::Bandage(){ UseFirstStack("FieldWrap"); }
void ARuinsMapCharacter::FirstAid(){ UseFirstStack("FieldKit"); }
void ARuinsMapCharacter::Tonic(){ UseFirstStack("FocusTonic"); }
FName ARuinsMapCharacter::EquippedAttackItem() const
{
    for (const auto& Slot : InventoryComponent->Slots)
    {
        const FName ID = Slot.Item.ItemID;
        if (ID == "ScoutBow" || ID == "SurveyBlade" || ID == "LanternCaster" || ID == "SunMaul") return ID;
    }
    return NAME_None;
}

void ARuinsMapCharacter::RefreshHandWeapon()
{
    if (!HasAuthority()) return;
    RaidItems = InventoryComponent->Contents();
    VisibleWeapon = EquippedAttackItem();
    ApplyHeldWeapon(VisibleWeapon);
}

void ARuinsMapCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, RaidItems, COND_OwnerOnly);
    DOREPLIFETIME(ARuinsMapCharacter, VisibleWeapon);
    DOREPLIFETIME_CONDITION(ARuinsMapCharacter, NetworkRaidOutcome, COND_OwnerOnly);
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
}

void ARuinsMapCharacter::ServerMoveRaidItem_Implementation(int32 UID, bool bRotated, FIntPoint Cell, int32 Slot)
{
    if (!HasNetworkRaidStatus() || !CanResolveAttack() || Locomotion->IsAttacking()) return;
    if (Slot < INDEX_NONE || Slot >= InventoryComponent->GetSlots().Num() ||
        (Slot == INDEX_NONE && (Cell.X < 0 || Cell.Y < 0 || Cell.X >= InventoryComponent->GridWidth ||
          Cell.Y >= InventoryComponent->GridHeight))) return;
    if (!InventoryComponent->MoveDraggedItem(InventoryComponent, UID, bRotated, Cell, Slot))
        ClientRaidInteractionNotice(TEXT("物品位置已变化或目标空间不足"));
}

void ARuinsMapCharacter::OnRep_RaidItems()
{
    if (!InventoryComponent->ItemTable)
        InventoryComponent->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    InventoryComponent->LoadContents(RaidItems);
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
    SetWeaponGrip();
}

void ARuinsMapCharacter::SetWeaponGrip()
{
    const bool bBow = HeldItem == "ScoutBow";
    if (!HandWeapon->GetStaticMesh()) return;
    const auto* Body = GetMesh()->GetSkeletalMeshAsset();
    const FTransform Hand(Body->GetComposedRefPoseMatrix(TEXT("hand_r")));
    // In mesh space the reference palm sits below the wrist and faces +Y.
    const FVector Palm = Hand.GetLocation() + FVector(2.f, 1.f, -8.f);
    const FQuat WeaponAxis = bBow ? FRotator(0,90,0).Quaternion() : FQuat(FVector::ForwardVector,-HALF_PI);
    // Authored rest-space grip offsets. The bow rail is level when both elbows are at the ribs.
    const FQuat GripRotation = bBow ? FQuat(-.8268989, -.0492736, .2202329, .5150804)
        : FQuat(FVector::UpVector, FMath::DegreesToRadians(115.f)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-52.f));
    const FQuat Facing = GripRotation * WeaponAxis;
    const FVector Grip = bBow ? FVector(-13,0,4.3) : FVector(0,0,HeldItem == "SunMaul" ? 13.f : 7.8f);
    const FTransform Weapon(Facing, Palm - Facing.RotateVector(Grip));
    HandWeapon->SetRelativeTransform(Weapon.GetRelativeTransform(Hand));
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

void ARuinsMapCharacter::MulticastAttackMotion_Implementation(bool bBow)
{
    if (!HasAuthority())
        Locomotion->PlayAttack(bBow ? CrossbowShot : SwordSlash, FSimpleDelegate());
}

void ARuinsMapCharacter::StartAuthorityAttack()
{
    if (!CanResolveAttack() || Locomotion->IsAttacking()) return;
    CancelItemUse();
    const FName ID = EquippedAttackItem();
    if (ID.IsNone()) { ShowNotice(TEXT("请先装备武器")); return; }
    const float Now = GetWorld()->GetTimeSeconds();
    if (ID == "SurveyBlade" || ID == "SunMaul")
    {
        SwingHits.Reset();
        if (Locomotion->PlayAttack(SwordSlash, FSimpleDelegate(),
            TDelegate<void(float, float)>::CreateUObject(this, &ARuinsMapCharacter::SweepMeleeWindow)))
            MulticastAttackMotion(false);
        return;
    }
    if (ID == "ScoutBow")
    {
        const bool bBow = ID == "ScoutBow";
        if (bBow && Now < ShotReady) return;
        if (bBow && !InventoryComponent->GetGridItems().ContainsByPredicate([](const FInventoryItem& Item)
            { return Item.ItemID == "StoneBolt" && Item.StackCount > 0; }))
        {
            ShowNotice(TEXT("背包弹药不足"));
            return;
        }
        if (Locomotion->PlayAttack(bBow ? CrossbowShot : SwordSlash,
            FSimpleDelegate::CreateUObject(this, &ARuinsMapCharacter::ReleaseAttack, ID)) && bBow)
        {
            ShotReady = Now + .85f;
            MulticastAttackMotion(true);
        }
        return;
    }
    if (ID == "LanternCaster" && Now < ShotReady) return;
    ReleaseAttack(ID);
}

void ARuinsMapCharacter::ReleaseAttack(FName ID)
{
    if (!CanResolveAttack() || EquippedAttackItem() != ID) return;
    FVector Eye;
    FRotator Aim;
    if (const auto* PC = Cast<APlayerController>(GetController())) PC->GetPlayerViewPoint(Eye, Aim);
    else GetActorEyesViewPoint(Eye, Aim);
    const FVector Direction = Aim.Vector();
    if (ID == "ScoutBow" || ID == "LanternCaster")
    {
        const bool bBow = ID == "ScoutBow";
        if (!InventoryComponent->ConsumeOne(bBow ? FName("StoneBolt") : FName("GlowRound")))
        {
            ShowNotice(TEXT("背包弹药不足"));
            return;
        }
        if (!bBow) ShotReady = GetWorld()->GetTimeSeconds() + .55f;
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsRanged), false, this);
        FVector Target = Eye + Direction * 6500.f;
        FHitResult AimHit;
        if (GetWorld()->LineTraceSingleByChannel(AimHit, Eye, Target, ECC_Visibility, Params))
            Target = AimHit.ImpactPoint;
        const FVector Origin = bBow && HandWeapon->GetStaticMesh()
            ? HandWeapon->GetComponentTransform().TransformPosition(FVector(15,0,4))
            : GetPawnViewLocation();
        if (FVector::DotProduct(Target-Origin, Direction) <= 0.f) return;
        FHitResult Impact;
        if (GetWorld()->LineTraceSingleByChannel(Impact, Origin,
            Target + (Target-Origin).GetSafeNormal()*2.f, ECC_Visibility, Params))
            ApplyWeaponDamage(Impact.GetActor(), bBow ? 30.f : 45.f);
        return;
    }
}

void ARuinsMapCharacter::ApplyWeaponDamage(AActor* Target, float Damage)
{
    if (!IsValid(Target) || (HasNetworkRaidStatus() && Target->IsA<ARuinsMapCharacter>())) return;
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
    return CanControl() && (Weapon == "ScoutBow" || Weapon == "LanternCaster");
}

void ARuinsMapCharacter::SweepMeleeWindow(float From, float To)
{
    if (!CanResolveAttack() || !SwordSlash || !HandWeapon->GetStaticMesh()) return;
    const auto& Skeleton = SwordSlash->GetSkeleton()->GetReferenceSkeleton();
    const int32 HandIndex = Skeleton.FindBoneIndex(TEXT("hand_r"));
    if (HandIndex == INDEX_NONE) return;

    const bool bHammer = HeldItem == "SunMaul";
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
            GetWorld()->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, ECC_Visibility,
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
}
void ARuinsMapCharacter::CloseStorage()
{
    if(!StoragePanel)return;
    if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(StoragePanel.ToSharedRef());
    SearchedChest.Reset();StoragePanel.Reset();bInventoryOpen=false;
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    if(auto* PC=StorageController.Get())
    {
        for(const auto& Actor:HiddenForStorage)
            if(Actor.IsValid())PC->HiddenActors.Remove(Actor.Get());
        PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;
    }
    HiddenForStorage.Reset();StorageController.Reset();OnInventoryClosed();
}
void ARuinsMapCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseStorage();
    RemoveMapWidgets();
    CancelItemUse();
    Super::EndPlay(Reason);
}

void ARuinsMapCharacter::UnPossessed()
{
    CancelItemUse();
    Locomotion->StopAttack();
    CloseStorage();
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
    InteractionTarget.Reset();
    InteractionPrompt.Empty();
    if (bInventoryOpen) return;
    float BestScore = TNumericLimits<float>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Candidate = *It;
        float Distance = GetDistanceTo(Candidate);
        float Radius = 200.f;
        FVector TargetLocation = Candidate->GetActorLocation() + FVector(0.f, 0.f, 35.f);
        FString Prompt;
        if (const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate))
        {
            Distance = Door->InteractionDistance(this);
            Radius = Door->InteractionRadius;
            TargetLocation = Door->GetInteractionLocation();
            Prompt = Door->bLocked ? (HasKey(Door->KeyId) ? TEXT("E  解锁并开门") : TEXT("已上锁 · 需要钥匙 ") + Door->KeyId.ToString())
                                  : (Door->bOpen ? TEXT("E  关门") : TEXT("E  开门"));
        }
        else if (const AExtractionChest* Chest = Cast<AExtractionChest>(Candidate))
        {

            Prompt = Chest->bLocked ? TEXT("已上锁 · 先搜索关联宝箱") : (TEXT("E  搜索") + Chest->LootLabel());
        }
        else if(auto* Ground=Cast<ARaidGroundLoot>(Candidate)){
            if(!Ground->Reachable(this))continue;
            Radius=GetDefault<URaidLootSettings>()->SearchRadius;TargetLocation=Ground->GetActorLocation();Prompt=TEXT("E  拾取");
        }
        else if (auto* Altar=Cast<ARuinsCoreAltar>(Candidate)){Radius=220;Prompt=Altar->Prompt();}
        else if (Candidate->IsA<AExtractionGold>()) Prompt = TEXT("E  拾取金币");
        else continue;
        if (Distance > Radius || Distance >= BestScore) continue;

        // Do not interact through a wall. The imported visible chest may be a separate actor.
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsInteraction), false, this);
        if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0.f, 0.f, 35.f), TargetLocation, ECC_Visibility, Query))
        {
            const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate);
            const bool bDoorLeaf = Door && (Hit.GetActor() == Door->LeftLeaf || Hit.GetActor() == Door->RightLeaf);
            const bool bLootVisual = Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual"))
                && FVector::Dist(Hit.ImpactPoint, TargetLocation) <= 100.f;
            if (Hit.GetActor() != Candidate && !bDoorLeaf && !bLootVisual) continue;
        }
        BestScore = Distance;
        InteractionTarget = Candidate;
        InteractionPrompt = Prompt;
    }
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->NearSite(GetActorLocation())) InteractionPrompt=TEXT("E  调查遗迹");
}

void ARuinsMapCharacter::ClientRaidInteractionNotice_Implementation(const FString& NoticeText)
{
    ShowNotice(NoticeText);
}

void ARuinsMapCharacter::ServerRaidInteract_Implementation()
{
    if (!HasNetworkRaidStatus() || !CanResolveAttack()) return;
    RefreshInteraction();
    AActor* Target = InteractionTarget.Get();
    if (auto* Chest = Cast<AExtractionChest>(Target))
    {
        // 初次交互搜索，之后每次交互尝试拿取一摞。
        const bool bAlreadySearched = SearchedChest.Get() == Chest;
        if (!Chest->Open(this))
        {
            ClientRaidInteractionNotice(TEXT("当前无法搜索容器"));
            return;
        }
        SearchedChest = Chest;
        const auto Contents = Chest->Loot->GetGridItems();
        if (Contents.IsEmpty())
        {
            ClientRaidInteractionNotice(TEXT("容器已空"));
            return;
        }
        if (!bAlreadySearched)
        {
            ClientRaidInteractionNotice(TEXT("搜索完成 · 再按 E 拾取一摞"));
            return;
        }
        const bool bMoved = InventoryComponent->AutoTransfer(Chest->Loot, Contents[0].UID);
        if (bMoved) Chest->SyncLoot();
        ClientRaidInteractionNotice(bMoved ? FString(TEXT("已从容器拾取")) : FString(TEXT("背包空间不足")));
    }
    else if (auto* Door = Cast<ARuinsMapDoor>(Target))
    {
        if (!Door->Interact(this)) ClientRaidInteractionNotice(TEXT("当前无法开门，请检查钥匙"));
    }
    else if (auto* Ground = Cast<ARaidGroundLoot>(Target)) PickupGround(Ground);
    else if (auto* Altar = Cast<ARuinsCoreAltar>(Target)) Altar->Offer(this);
}

void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;
    if (HasNetworkRaidStatus())
    {
        ServerRaidInteract();
        return;
    }
    RefreshInteraction();
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->Survey(GetActorLocation())) {ShowNotice(TEXT("调查已记录 · 请在本局安全撤离"));return;}
    AActor* Target = InteractionTarget.Get();
    if (ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Target)) Door->Interact(this);
    else if (AExtractionChest* Chest = Cast<AExtractionChest>(Target))
    {
        const bool First=!Chest->bOpened;
        if (Chest->Open(this))
        {

            if(First)ShowNotice(FString::Printf(TEXT("已搜索 · +%d 金币"),Chest->GoldReward));
            if (First && !Chest->ChainGroup.IsNone())
                for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                    if (It->KeyId == Chest->ChainGroup) { GrantKey(Chest->ChainGroup); break; }
        }
        else ShowNotice(Chest->bLocked ? TEXT("需要先搜索关联宝箱") : TEXT("无法搜刮 · 请检查背包空间和箱内余量"));
    }
    else if(auto* Ground=Cast<ARaidGroundLoot>(Target)) PickupGround(Ground);
    else if(auto* Altar=Cast<ARuinsCoreAltar>(Target)) Altar->Offer(this);
    else if (AExtractionGold* Gold = Cast<AExtractionGold>(Target))
    {
        const int32 Amount = Gold->Amount;
        if (Gold->Collect(this)) ShowNotice(FString::Printf(TEXT("+%d 金币"), Amount));
    }
    RefreshInteraction();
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
    if(!HasAuthority() || !Ground || !Ground->Reachable(this))return;
    auto Contents=Ground->Items->GetGridItems();
    if(Contents.IsEmpty())return;
    auto& Stack=Contents[0];
    int32 Count=InventoryComponent->ReceiveLoot(Stack.ItemID,Stack.StackCount);
    if(!Count){ShowNotice(TEXT("背包空间不足 · Tab 整理"));return;}
    Stack.StackCount-=Count;if(!Stack.StackCount)Contents.Reset();
    Ground->Items->LoadContents(Contents);Ground->Sync();
    ClientRaidInteractionNotice(FString::Printf(TEXT("已拾取 ×%d"),Count));
}
bool ARuinsMapCharacter::DropAtFeet(UInventoryComponent* From,int32 UID)
{
    auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
    FInventoryItem I;
    if(!HasAuthority() || !bInventoryOpen || (From!=InventoryComponent && From!=Q->Safe) || !From->FindItem(UID,I))return false;
    FHitResult Floor;
    if(!GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,230),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DropFloor),false,this)))return false;
    FTransform T(Floor.ImpactPoint+FVector(0,0,14));
    auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
    if(!Ground)return false;
    Ground->PointID=FGuid::NewGuid().ToString();
    Ground->Items->ItemTable=InventoryComponent->ItemTable;
    Ground->Items->GridWidth=Ground->Items->GridHeight=FMath::Max(InventoryComponent->GridWidth,InventoryComponent->GridHeight);
    Ground->AppearanceChance=0;
    auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(Ground->PointID);
    I.GridX=I.GridY=0;I.Container=EContainerType::Grid;I.SlotIndex=INDEX_NONE;
    Record.Items={I};Record.Searched=true;
    Ground->FinishSpawning(T);
    const auto Before=From->Contents();From->DropItem(UID);
    if(From==Q->Safe && !Q->SaveStorage()){
        From->LoadContents(Before);Ground->Items->LoadContents({});Ground->Sync();return false;
    }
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
