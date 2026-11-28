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

UCLASS(meta=(DisplayName="敌人角色"))
class WANGYI_API AEnemyCharacter : public ACombatCharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="感知组件", AllowPrivateAccess = true))
	UAIPerceptionComponent* AIPerceptionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="视觉感知配置", AllowPrivateAccess = "true"))
	UAISenseConfig_Sight* SightConfig;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="界面组件", AllowPrivateAccess = "true"))
	UWidgetComponent* WidgetComponent;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="搜刮", meta=(DisplayName="金币奖励"))
	int32 GoldReward = 10;

	UPROPERTY(EditAnywhere, Category="人工智能", meta=(DisplayName="射击参数"))
	UAIDataAsset* AICharacterAsset;

	UPROPERTY(EditAnywhere, Category="界面", meta=(DisplayName="血条控件类"))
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
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="死亡", meta=(DisplayName="死亡动画"))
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
