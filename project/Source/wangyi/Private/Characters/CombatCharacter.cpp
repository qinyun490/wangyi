// Fill out your copyright notice in the Description page of Project Settings.


#include "Characters/CombatCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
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

	// 战斗态：所有怪都失去目标之后，按宽限倒数退出（HUD 血条随之变回绿色）。
	// 写在 Tick 而不是挂 timer —— 自动化测试可以直接 Tick(10.f) 把时间推过去，不必真等 3 秒。
	if (!bInCombat) return;

	for (auto It = CombatDetectors.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();   // 怪已被销毁，不能算它还在盯着我
		}
	}

	if (CombatDetectors.Num() > 0)
	{
		CombatExitCountdown = CombatExitGraceSeconds;   // 还有怪盯着，宽限补满
		return;
	}

	CombatExitCountdown -= DeltaTime;
	if (CombatExitCountdown <= 0.f)
	{
		bInCombat = false;
		RefreshHUD();
	}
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

// ==== 战斗态（被怪物发现）====

void ACombatCharacter::NotifyDetectedBy(AActor* Detector, bool bDetected)
{
	if (!HasAuthority() || !Detector) return;

	if (bDetected)
	{
		CombatDetectors.Add(Detector);
		CombatExitCountdown = CombatExitGraceSeconds;   // 有怪盯着我 → 宽限补满
		if (!bInCombat)
		{
			bInCombat = true;
			RefreshHUD();
		}
		return;
	}

	CombatDetectors.Remove(Detector);
	if (CombatDetectors.Num() > 0) return;   // 还有别的怪盯着我 → 不脱战

	// 最后一个怪失去目标：开始走宽限（Tick 里倒数），而不是立刻脱战
	if (CombatExitCountdown <= 0.f)
	{
		CombatExitCountdown = CombatExitGraceSeconds;
	}
}