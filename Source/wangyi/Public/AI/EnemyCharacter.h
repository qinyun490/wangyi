// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "UObject/WeakObjectPtr.h"
#include "Components/WidgetComponent.h"
#include "Perception/AIPerceptionTypes.h"
#include "EnemyCharacter.generated.h"

class UAIDataAsset;
class UAISenseConfig_Sight;
class UAIPerceptionComponent;
class UEnemyHealthWidget;
class UAnimSequence;

UCLASS()
class WANGYI_API AEnemyCharacter : public ACombatCharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = true))
	UAIPerceptionComponent* AIPerceptionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UAISenseConfig_Sight* SightConfig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	UWidgetComponent* WidgetComponent;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot")
	int32 GoldReward = 10;

	UPROPERTY(EditAnywhere, Category = "AI")
	UAIDataAsset* AICharacterAsset;

	UPROPERTY(EditAnywhere, Category = "UI")
	TSubclassOf<UEnemyHealthWidget> HealthBarWidgetClass;
	
	
	TArray<TWeakObjectPtr<AActor>> PerceivedEnemies;
	TWeakObjectPtr<AActor> CurrentEnemy;
	

	FVector LastLocation = FVector::ZeroVector;
	bool bHasLastLocation = false;

	float CurrentYawOffset = 0.0f;
	float CurrentPitchOffset = 0.0f;
	float AimoffsetTimer = 0.0f;
	int32 BurstShotsFired = 0;
	float BurstCooldownTimer = 0.0f;

public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Death")
    TObjectPtr<UAnimSequence> DeathAnimation;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void FinishDeath() override;
private:
    UPROPERTY(ReplicatedUsing=OnRep_DeathStart)
    double DeathStart = -1.0;
    UFUNCTION() void OnRep_DeathStart();
    FTimerHandle DeathFinishTimer;
    double DeathCleanupDeadline = 0.0;
    void CheckDeathPlayback();
public:
	AEnemyCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void RefreshHUD() override;
	virtual void Died() override;
	UFUNCTION()
	void OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	void UpdateCurrentEnemy();
};
