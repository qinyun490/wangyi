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

	// 追击时停在离目标多远才开打。近战要贴脸、远程要拉开，所以不能写死——
	// 行为树的移动任务（BTTaskNode_Move）读这个值，各型在构造函数里给自己的数。
	// 写死的话近战怪会停在够不着的距离上对着空气挥砍。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI|Combat", meta = (ClampMin = "50"))
	float AttackRange = 500.f;

	UFUNCTION(BlueprintPure, Category = "AI|Combat")
	float GetPreferredAttackRange() const { return AttackRange; }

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

	// ==== 死亡动画（2026-11-16 从 main 接入）====
	// 敌人不是"一死就消失"：先播死亡动画，播完才由 FinishDeath() 销毁。
	// 死亡起点用服务器时间并复制给客户端，两端播的是同一段动画、同一进度。
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Death")
	TObjectPtr<UAnimSequence> DeathAnimation;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 是否已进入死亡流程（死亡起点已置）。派生类用它决定"还要不要继续播行走/攻击动作"
	bool IsDying() const { return DeathStart >= 0.0; }

	// 开火前播一段攻击动作。基类什么都不做；AMJEnemyBase 用 AttackAnimations 池实现（单节点动画，不依赖 AnimBP）。
	virtual void PlayAttackAnimation() {}

protected:
	// 不立即 Destroy()，而是按动画时长挂一个定时器，等播完再交给 Super 收尾
	virtual void FinishDeath() override;

private:
	UPROPERTY(ReplicatedUsing=OnRep_DeathStart)
	double DeathStart = -1.0;

	UFUNCTION()
	void OnRep_DeathStart();

	FTimerHandle DeathFinishTimer;

	// 定时轮询：动画真的播到头（或本机是专用服务器）才允许销毁
	void CheckDeathPlayback();
};
