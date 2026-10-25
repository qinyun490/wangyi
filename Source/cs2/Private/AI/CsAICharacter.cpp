// Fill out your copyright notice in the Description page of Project Settings.


#include "AI/CsAICharacter.h"
#include "UI/CsAIWidget.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "AI/AIDataAsset.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Controller.h"
#include "AI/CsAIController.h"
#include "BrainComponent.h"

ACsAICharacter::ACsAICharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	AIPerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(FName("AIPerceptionComponent"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(FName("SightConfig"));

	SightConfig->SightRadius = 1000.0f;                    // 视距:能看多远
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

void ACsAICharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AIPerceptionComponent)
	{
		AIPerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &ACsAICharacter::OnPerceptionUpdated);
	}
	
	if (WidgetComponent && HealthBarWidgetClass)
	{
		WidgetComponent->SetWidgetClass(HealthBarWidgetClass);
	}
}

void ACsAICharacter::Tick(float DeltaTime)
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

void ACsAICharacter::RefreshHUD()
{
	if (!WidgetComponent) return;

	UCsAIWidget* Bar = Cast<UCsAIWidget>(WidgetComponent->GetUserWidgetObject());
	if (Bar)
	{
		Bar->UpdateHealth(Health, MaxHealth);
	}
}

void ACsAICharacter::Died()
{
	AController* MyController = GetController();
	if (ACsAIController* AIC = Cast<ACsAIController>(MyController))
	{
		if (UBrainComponent* Brain = AIC->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("Died"));
		}
	}
	Super::Died();
	if (MyController)
	{
		MyController->Destroy();
	}
}

void ACsAICharacter::OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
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

void ACsAICharacter::UpdateCurrentEnemy()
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

