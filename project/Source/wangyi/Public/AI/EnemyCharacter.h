// 系统：AI / 职责：敌人角色基类，继承ACombatCharacter，增加感知、行为树、血条UI、战利品金币 / 信号：无 / 方法：BeginPlay, Tick, RefreshHUD, Died, OnPerceptionUpdated, UpdateCurrentEnemy / 依赖：ACombatCharacter, UAIDataAsset, UAIPerceptionComponent
// 挂载场景：关卡中作为AI角色放置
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
	AEnemyCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void RefreshHUD() override;
	virtual void Died() override;
	UFUNCTION()
	void OnPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	void UpdateCurrentEnemy();
};
