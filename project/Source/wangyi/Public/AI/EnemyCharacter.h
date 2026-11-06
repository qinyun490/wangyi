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
class AMJPatrolRoute;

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

	// 巡逻队路线：被 MJPatrolSquadSpawner 指定后，Patrol 任务会沿这条路线行进而不是随机游荡；
	// 普通怪留空即可
	UPROPERTY(BlueprintReadOnly, Category = "AI|Patrol")
	TWeakObjectPtr<AMJPatrolRoute> PatrolRoute;

	// 指定巡逻路线（刷怪器在起 AI 之前调用，避免第一帧先跑偏）
	UFUNCTION(BlueprintCallable, Category = "AI|Patrol")
	void AssignPatrolRoute(AMJPatrolRoute* InRoute);

	// 当前巡逻路线，没有则返回 nullptr
	UFUNCTION(BlueprintPure, Category = "AI|Patrol")
	AMJPatrolRoute* GetPatrolRoute() const { return PatrolRoute.Get(); }

	// 设置视觉感知半径（子类按自己的定位调"看得多远"）
	UFUNCTION(BlueprintCallable, Category = "AI")
	void SetSightRadius(float NewRadius);

	
	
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
