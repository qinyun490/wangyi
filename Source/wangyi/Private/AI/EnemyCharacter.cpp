// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/EnemyCharacter.h"
#include "Gameplay/RaidLoot.h"
#include "UI/EnemyHealthWidget.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "AI/AIDataAsset.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Controller.h"
#include "AI/EnemyAIController.h"
#include "BrainComponent.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Weapons/Weapon_Base.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AEnemyCharacter::AEnemyCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	AIPerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(FName("AIPerceptionComponent"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(FName("SightConfig"));

	SightConfig->SightRadius = 800.0f;                    // 视距:能看多远
	SightConfig->LoseSightRadius = 1500.0f;                // 丢失视距:多远才"跟丢"
	SightConfig->PeripheralVisionAngleDegrees = 45.0f;     // 视野角:扇形总角度
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;   // 检测敌人
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;  // 检测中立
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;// 检测友军

	AIPerceptionComponent->ConfigureSense(*SightConfig);
	AIPerceptionComponent->SetDominantSense(UAISenseConfig_Sight::StaticClass());

	WidgetComponent = CreateDefaultSubobject<UWidgetComponent>(FName("WidgetComponent"));
	WidgetComponent->SetupAttachment(GetCapsuleComponent());
	WidgetComponent->SetWidgetSpace(EWidgetSpace::Screen);             // 世界空间,SetDrawSize 才生效
	WidgetComponent->SetDrawSize(FVector2D(100.f, 15.f));             // 世界单位,100 宽约 1 米
	WidgetComponent->SetRelativeLocation(FVector(0.f, 0.f, 90.f));    // 抬到头顶
}

void AEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AIPerceptionComponent)
	{
		AIPerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &AEnemyCharacter::OnPerceptionUpdated);
	}
	
	if (WidgetComponent && HealthBarWidgetClass)
	{
		WidgetComponent->SetWidgetClass(HealthBarWidgetClass);
	}
}

void AEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!AICharacterAsset) return;

	AimoffsetTimer += DeltaTime;
	if (AimoffsetTimer >= AICharacterAsset->AimOffsetRefreshInterval)
	{
		CurrentPitchOffset = FMath::FRandRange(-AICharacterAsset->AimErrorDegrees, AICharacterAsset->AimErrorDegrees);
		CurrentYawOffset = FMath::FRandRange(-AICharacterAsset->AimErrorDegrees, AICharacterAsset->AimErrorDegrees);
		AimoffsetTimer = 0;
	}
}

void AEnemyCharacter::RefreshHUD()
{
	if (!WidgetComponent) return;

	UEnemyHealthWidget* Bar = Cast<UEnemyHealthWidget>(WidgetComponent->GetUserWidgetObject());
	if (Bar)
	{
		Bar->UpdateHealth(Health, MaxHealth);
	}
}

void AEnemyCharacter::Died()
{
	if (!HasAuthority() || DeathStart >= 0.0) return;
    const AGameStateBase* State = GetWorld()->GetGameState();
    DeathStart = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    GetDefault<URaidLootSettings>()->DropFor(this);
    AAIController* AI = Cast<AAIController>(GetController());
    if (AI)
    {
        if (auto* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Died"));
        AI->StopMovement();
        AI->ClearFocus(EAIFocusPriority::Gameplay);
    }
    if (IsValid(CurrentWeapon)) CurrentWeapon->StopFire();
    AIPerceptionComponent->SetComponentTickEnabled(false);
    OnRep_DeathStart();
    ForceNetUpdate();
    Super::Died();
    if (IsValid(AI)) AI->Destroy();
}

void AEnemyCharacter::OnRep_DeathStart()
{
    if (DeathStart < 0.0) return;
    SetActorTickEnabled(false);
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->DisableMovement();
    SetActorEnableCollision(false);
    WidgetComponent->SetVisibility(false);
    if (!DeathAnimation) return;
    auto* BodyMesh = GetMesh();
    BodyMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    BodyMesh->bPauseAnims = false;
    BodyMesh->GlobalAnimRateScale = 1.f;
    BodyMesh->PlayAnimation(DeathAnimation,false);
    BodyMesh->SetPlayRate(1.f);
    const AGameStateBase* State = GetWorld()->GetGameState();
    const double Elapsed = State ? State->GetServerWorldTimeSeconds()-DeathStart : 0.0;
    BodyMesh->SetPosition(FMath::Clamp(float(Elapsed)*DeathAnimation->RateScale,0.f,DeathAnimation->GetPlayLength()),false);
}

void AEnemyCharacter::FinishDeath()
{
    if (!DeathAnimation || DeathAnimation->RateScale <= 0.f)
    {
        Super::FinishDeath();
        return;
    }
    const float Duration = DeathAnimation->GetPlayLength()/DeathAnimation->RateScale;
    DeathCleanupDeadline = GetWorld()->GetTimeSeconds() + Duration + 2.f;
    GetWorldTimerManager().SetTimer(DeathFinishTimer, this, &AEnemyCharacter::CheckDeathPlayback, Duration + 1.f/30.f, false);
}

void AEnemyCharacter::CheckDeathPlayback()
{
    if (GetNetMode() == NM_DedicatedServer || GetWorld()->GetTimeSeconds() >= DeathCleanupDeadline
        || GetMesh()->GetPosition() >= DeathAnimation->GetPlayLength()-KINDA_SMALL_NUMBER)
    {
        Super::FinishDeath();
        return;
    }
    GetWorldTimerManager().SetTimer(DeathFinishTimer, this, &AEnemyCharacter::CheckDeathPlayback, 1.f/30.f, false);
}

void AEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AEnemyCharacter,DeathStart);
}
void AEnemyCharacter::OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Actor || !Cast<APawn>(Actor) || !Cast<APawn>(Actor)->IsPlayerControlled()) return;
	if (Stimulus.WasSuccessfullySensed())
	{
		PerceivedEnemies.Add(Actor);
	}
	else
	{
		PerceivedEnemies.Remove(Actor);
		if (!PerceivedEnemies.Num())
		{
			LastLocation = Stimulus.StimulusLocation;
			bHasLastLocation = true;
		}
	}
	UpdateCurrentEnemy();
}

void AEnemyCharacter::UpdateCurrentEnemy()
{
	if (CurrentEnemy.IsValid() && PerceivedEnemies.Contains(CurrentEnemy)) return;

	CurrentEnemy = nullptr;
	float ClosestDistance = FLT_MAX;
	for (TWeakObjectPtr<AActor> Enemy : PerceivedEnemies)
	{
		AActor* EnemyActor = Enemy.Get();
		if (!EnemyActor) continue;
		float Distance = FVector::DistSquared(GetActorLocation(), EnemyActor->GetActorLocation());
		if (Distance < ClosestDistance)
		{
			ClosestDistance = Distance;
			CurrentEnemy = Enemy;
		}
	}
}
